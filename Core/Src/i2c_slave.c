#include "i2c_slave.h"

#include "board_config.h"
#include "main.h"
#include "status_regs.h"

#define ERROR_FLAGS (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO | I2C_SR1_OVR)

extern I2C_HandleTypeDef hi2c1;

/* Shared with the interrupts below. */
static reg_port_t port;
static volatile bool active;  /* addressed, and the transfer has not ended yet */
static volatile bool sending;
static volatile uint32_t start_ms;

static void block_irqs(void)
{
  HAL_NVIC_DisableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_DisableIRQ(I2C1_ER_IRQn);
}

static void allow_irqs(void)
{
  HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);
}

static void end_transfer(void)
{
  active = false;
  sending = false;
}

static void listen(void)
{
  end_transfer();
  I2C1->OAR1 = I2C_ADDRESSINGMODE_7BIT | PDB_I2C_ADDRESS << 1; /* board_config.h decides */
  I2C1->CR1 |= I2C_CR1_ACK;
  I2C1->CR2 |= I2C_CR2_ITEVTEN | I2C_CR2_ITBUFEN | I2C_CR2_ITERREN;
}

void i2c_slave_init(void)
{
  reg_port_init(&port);
  listen();
}

void i2c_slave_publish(const pdb_status_t *s)
{
  uint8_t regs[STATUS_REGS_SIZE];
  status_regs_build(regs, s);

  block_irqs();
  reg_port_publish(&port, regs);
  allow_irqs();
}

void i2c_slave_task(uint32_t now)
{
  block_irqs();
  /* start_ms may be newer than now, hence the signed compare */
  if (active && (int32_t)(now - start_ms) >= (int32_t)I2C_TIMEOUT_MS) {
    I2C1->CR1 |= I2C_CR1_SWRST; /* releases SCL and SDA */
    I2C1->CR1 &= ~I2C_CR1_SWRST;
    hi2c1.State = HAL_I2C_STATE_READY; /* keeps the HAL from setting up the pins again */
    if (HAL_I2C_Init(&hi2c1) == HAL_OK)
      listen(); /* otherwise active stays set and the next call tries again */
  }
  allow_irqs();
}

/* AF is the master's normal way to end a read. */
static void handle_errors(uint32_t sr1)
{
  if (sr1 & ERROR_FLAGS) {
    I2C1->SR1 = ~(sr1 & ERROR_FLAGS);
    end_transfer();
  }
}

void i2c_slave_ev_irq(void)
{
  uint32_t sr1 = I2C1->SR1;

  /* The end of the previous transfer comes before the start of the next one. */
  handle_errors(sr1);
  if (sr1 & I2C_SR1_RXNE)
    reg_port_write(&port, (uint8_t)I2C1->DR);
  if (sr1 & I2C_SR1_STOPF) {
    I2C1->CR1 |= I2C_CR1_PE; /* this write clears STOPF */
    end_transfer();
  }
  if (sr1 & I2C_SR1_ADDR) {
    /* Reading SR2 clears ADDR, so read it nowhere else. */
    sending = (I2C1->SR2 & I2C_SR2_TRA) != 0;
    if (sending)
      reg_port_begin_read(&port);
    else
      reg_port_begin_write(&port);
    start_ms = HAL_GetTick();
    active = true;
  }
  if (sr1 & I2C_SR1_TXE) /* always written, or the interrupt would repeat forever */
    I2C1->DR = sending ? reg_port_read(&port) : 0xFFu;
}

void i2c_slave_er_irq(void)
{
  handle_errors(I2C1->SR1);
}
