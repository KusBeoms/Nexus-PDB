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

static void backup_write(uint32_t value)
{
  RTC->BKP0R = value;
}

uint8_t fault_guard_boot(void)
{
  uint32_t count = 0;

  __HAL_RCC_PWR_CLK_ENABLE();
  HAL_PWR_EnableBkUpAccess();

  /* Every reset also sets PINRSTF, so only the watchdog flag is meaningful. */
  if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDGRST))
  {
    count = RTC->BKP0R;
    count = (count < UINT8_MAX) ? count + 1u : UINT8_MAX;
  }
  backup_write(count);
  __HAL_RCC_CLEAR_RESET_FLAGS();
  return (uint8_t)count;
}

void fault_guard_clear(void)
{
  backup_write(0);
}
