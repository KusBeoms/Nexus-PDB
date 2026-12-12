/* Just enough of the STM32 registers to test fault_guard.c on this computer. */
#ifndef FAKE_MAIN_H
#define FAKE_MAIN_H

#include <stdint.h>

typedef struct { uint32_t BKP0R, BKP1R, BKP2R; } fake_rtc_t;
typedef struct { uint32_t AHB1ENR; } fake_rcc_t;
typedef struct { uint32_t BSRR; } fake_gpio_t;
typedef struct { uint32_t KR; } fake_iwdg_t;

extern fake_rtc_t fake_rtc;
extern fake_rcc_t fake_rcc;
extern fake_gpio_t fake_gpio;
extern fake_iwdg_t fake_iwdg;
extern int fake_watchdog_reset;

#define RTC (&fake_rtc)
#define RCC (&fake_rcc)
#define IWDG (&fake_iwdg)
#define EN_12V_GPIO_Port (&fake_gpio)
#define EN_12V_Pin 0x0400u
#define RCC_AHB1ENR_GPIOBEN 2u
#define RCC_FLAG_IWDGRST 1
#define __disable_irq() ((void)0)
#define __HAL_RCC_PWR_CLK_ENABLE() ((void)0)
#define HAL_PWR_EnableBkUpAccess() ((void)0)
#define __HAL_RCC_GET_FLAG(flag) ((void)(flag), fake_watchdog_reset)
#define __HAL_RCC_CLEAR_RESET_FLAGS() (fake_watchdog_reset = 0)

#endif
