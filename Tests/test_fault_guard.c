#include "../Core/Src/fault_guard.c"
#include "ut.h"

fake_rtc_t fake_rtc;
fake_rcc_t fake_rcc;
fake_gpio_t fake_gpio;
fake_iwdg_t fake_iwdg;
int fake_watchdog_reset;

static uint8_t reset_by_watchdog(void)
{
  fake_watchdog_reset = 1;
  return fault_guard_boot();
}

static uint8_t reset_by_button(void)
{
  fake_watchdog_reset = 0;
  return fault_guard_boot();
}

int main(void)
{
  /* random contents before the first power-on */
  fake_rtc = (fake_rtc_t){0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
  CHECK(reset_by_button() == 0);
  CHECK(fault_guard_saved_fault() == FLT_NONE);
  CHECK(!fault_guard_saved_inhibit());

  fault_guard_save_fault(FLT_12V_OV);
  fault_guard_save_inhibit(true);
  CHECK(reset_by_watchdog() == 1);
  CHECK(reset_by_watchdog() == 2);
  CHECK(fault_guard_saved_fault() == FLT_12V_OV);
  CHECK(fault_guard_saved_inhibit());

  fault_guard_save_inhibit(false);
  CHECK(reset_by_watchdog() == 3);
  CHECK(!fault_guard_saved_inhibit());

  fault_guard_save_inhibit(true);
  fault_guard_clear();
  CHECK(reset_by_watchdog() == 1);
  CHECK(reset_by_button() == 0);
  CHECK(fault_guard_saved_fault() == FLT_NONE);
  CHECK(!fault_guard_saved_inhibit());
  return 0;
}
