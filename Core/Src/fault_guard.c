#include "fault_guard.h"
#include "main.h"

#define IWDG_KEY_START 0xCCCCu

void fault_halt(void)
{
  __disable_irq();
  RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN;
  (void)RCC->AHB1ENR; /* the clock needs one read before the port accepts writes */
  EN_12V_GPIO_Port->BSRR = (uint32_t)EN_12V_Pin << 16;
  IWDG->KR = IWDG_KEY_START; /* in case the fault came before MX_IWDG_Init */
  for (;;)
  {
  }
}

/* The backup registers keep their value through a reset. */
#define RESET_COUNT (RTC->BKP0R)
#define SAVED_FAULT (RTC->BKP1R)
#define SAVED_INHIBIT (RTC->BKP2R)

uint8_t fault_guard_boot(void)
{
  uint32_t count = 0;

  __HAL_RCC_PWR_CLK_ENABLE();
  HAL_PWR_EnableBkUpAccess();

  /* Every reset also sets PINRSTF, so only the watchdog flag is meaningful. */
  if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST))
  {
    count = RESET_COUNT;
    count = (count < UINT8_MAX) ? count + 1u : UINT8_MAX;
  }
  else
  {
    SAVED_FAULT = FLT_NONE;
    SAVED_INHIBIT = 0;
  }
  RESET_COUNT = count;
  __HAL_RCC_CLEAR_RESET_FLAGS();
  return (uint8_t)count;
}

void fault_guard_clear(void)
{
  RESET_COUNT = 0;
}

void fault_guard_save_fault(pdb_fault_t fault)
{
  SAVED_FAULT = fault;
}

pdb_fault_t fault_guard_saved_fault(void)
{
  uint32_t fault = SAVED_FAULT;
  return (fault <= FLT_WATCHDOG) ? (pdb_fault_t)fault : FLT_WATCHDOG;
}

void fault_guard_save_inhibit(bool inhibit)
{
  SAVED_INHIBIT = inhibit;
}

bool fault_guard_saved_inhibit(void)
{
  return SAVED_INHIBIT != 0;
}
