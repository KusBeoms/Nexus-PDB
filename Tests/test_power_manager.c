#include <string.h>

#include "power_manager.h"
#include "ut.h"

static pm_t pm;
static pm_input_t in;
static pm_output_t out;
static uint32_t now;
static uint32_t boot_time = 1000;
static uint16_t v12_on; /* what the 12V output measures while it is on */

static void boot_after(uint8_t wdt_resets, uint16_t bt_mv, bool pg_low)
{
  now = boot_time;
  memset(&in, 0, sizeof in);
  memset(&out, 0, sizeof out);
  in.adc_valid = true;
  in.bt_mv = bt_mv;
  in.pg_low = pg_low;
  pm_init(&pm, wdt_resets, FLT_NONE, false, now);
}

static void boot(uint16_t bt_mv, bool pg_low)
{
  boot_after(0, bt_mv, pg_low);
}

static void step(void)
{
  now += 10;
  in.now_ms = now;
  in.v12_mv = out.en_12v ? v12_on : 0;
  pm_step(&pm, &in, &out);
  in.cmd_on = in.cmd_off = in.cmd_clear = false;
}

static void run(uint32_t ms)
{
  for (uint32_t t = 0; t < ms; t += 10)
    step();
}

static void run_to_on(void)
{
  run(1300);
  CHECK(out.en_12v);
}

/* Turning on */

static void auto_on_pd(void)
{
  boot(0, true);
  run(190);
  CHECK(out.state == ST_INIT); /* PG is not settled yet */
  run(910);
  CHECK(!out.en_12v);
  run(200);
  CHECK(out.en_12v && out.state == ST_PD && out.pd_good);
}

static void auto_on_battery(void)
{
  boot(13200, false);
  run_to_on();
  CHECK(out.state == ST_BATTERY && !out.pd_good);
}

static void no_on_below_13v2(void)
{
  boot(13190, false);
  run(1900);
  CHECK(!out.en_12v);
  run(2000);
  CHECK(out.state == ST_LOW_BATT && !out.en_12v);
}

static void on_conditions_must_hold_without_a_break(void)
{
  boot(13200, false);
  run(1100);
  in.bt_mv = 13190;
  run(10);
  in.bt_mv = 13200;
  run(900);
  CHECK(!out.en_12v);
  run(200);
  CHECK(out.en_12v);
}

static void usb_only(void)
{
  boot(0, false);
  run(5000);
  CHECK(out.state == ST_USB_ONLY && out.fault == FLT_NONE && !out.en_12v);
}

/* Battery protection */

static void low_batt_2s(void)
{
  boot(15000, false);
  run_to_on();
  in.bt_mv = 13190;
  run(1980);
  CHECK(out.en_12v);
  run(40);
  CHECK(!out.en_12v && out.state == ST_LOW_BATT);
  in.bt_mv = 13990;
  run(5000);
  CHECK(out.state == ST_LOW_BATT);
  in.bt_mv = 14000;
  run(1900);
  CHECK(!out.en_12v);
  run(1300);
  CHECK(out.en_12v);
}

static void sag_ignored(void)
{
  boot(15000, false);
  run_to_on();
  in.bt_mv = 12500;
  run(1500);
  in.bt_mv = 14500;
  run(3000);
  CHECK(out.en_12v);
}

static void critical_100ms(void)
{
  boot(15000, false);
  run_to_on();
  in.bt_mv = 11990;
  run(80);
  CHECK(out.en_12v);
  run(40);
  CHECK(!out.en_12v && out.state == ST_LOW_BATT);
}

static void pd_clears_low(void)
{
  boot(12500, false);
  run(3000);
  CHECK(out.state == ST_LOW_BATT);
  in.pg_low = true;
  run(1400);
  CHECK(out.en_12v && out.state == ST_PD);
}

static void usb_only_clears_low(void)
{
  boot(12500, false);
  run(3000);
  CHECK(out.state == ST_LOW_BATT);
  in.bt_mv = 0;
  run(10);
  CHECK(out.state == ST_USB_ONLY);
  in.bt_mv = 13500; /* a different battery, below the recovery voltage */
  run(1100);
  CHECK(out.en_12v && out.state == ST_BATTERY);
}

/* Changing between PD and battery */

static void handover(void)
{
  boot(15000, true);
  run_to_on();
  in.pg_low = false;
  for (int i = 0; i < 100; i++) {
    run(10);
    CHECK(out.en_12v);
  }
  CHECK(out.state == ST_BATTERY);
  in.pg_low = true;
  for (int i = 0; i < 100; i++) {
    run(10);
    CHECK(out.en_12v);
  }
  CHECK(out.state == ST_PD);
}

static void handover_low(void)
{
  boot(12500, true);
  run_to_on();
  in.pg_low = false;
  run(2100);
  CHECK(out.en_12v);
  run(150);
  CHECK(!out.en_12v);
}

static void pg_glitch(void)
{
  boot(0, true);
  run_to_on();
  in.pg_low = false;
  run(150);
  in.pg_low = true;
  run(500);
  CHECK(out.en_12v && out.state == ST_PD);
}

/* 12V output protection */

static void uv_retry_fault(void)
{
  v12_on = 5000;
  boot(15000, true);
  run(1300);
  CHECK(out.en_12v);
  run(160);
  CHECK(!out.en_12v && out.retry == 1);
  run(6000);
  CHECK(out.state == ST_FAULT && out.fault == FLT_12V_UV && out.retry == 3 && !out.en_12v);
  v12_on = 12000;
  in.cmd_clear = true;
  run(1100);
  CHECK(out.en_12v && out.retry == 0 && out.fault == FLT_NONE);
}

static void uv_ignored_while_starting(void)
{
  v12_on = 5000;
  boot(15000, true);
  run(1300); /* on at 1210 */
  v12_on = 12000;
  run(1000);
  CHECK(out.en_12v && out.retry == 0);
}

static void uv_detected_after_the_counter_comes_round(void)
{
  boot(15000, true);
  run(1210);
  CHECK(out.en_12v);
  uint32_t turned_on = now;
  run(1000);
  now = turned_on; /* 49.7 days later the counter has the same value again */
  v12_on = 5000;
  run(70);
  CHECK(!out.en_12v && out.retry == 1);
}

static void retry_resets(void)
{
  boot(15000, true);
  run_to_on();
  v12_on = 5000;
  run(100);
  CHECK(out.retry == 1);
  v12_on = 12000;
  run(1100);
  CHECK(out.en_12v && out.retry == 1);
  run(10000);
  CHECK(out.retry == 0);
}

static void ov_latches(void)
{
  boot(15000, true);
  run_to_on();
  v12_on = 13210;
  run(50);
  CHECK(out.fault == FLT_12V_OV && out.state == ST_FAULT && !out.en_12v);
  v12_on = 12000;
  run(5000);
  CHECK(!out.en_12v);
}

/* Losing the measurements */

static void adc_invalid(void)
{
  boot(15000, true);
  run_to_on();
  in.adc_valid = false;
  run(10);
  CHECK(!out.en_12v && out.state == ST_INIT);
  in.adc_valid = true;
  run(900);
  CHECK(!out.en_12v);
  run(200);
  CHECK(out.en_12v);
}

static void fault_survives_init(void)
{
  v12_on = 13500;
  boot(15000, true);
  run(1400);
  in.adc_valid = false;
  run(50);
  CHECK(out.state == ST_INIT);
  in.adc_valid = true;
  run(50);
  CHECK(out.state == ST_FAULT && out.fault == FLT_12V_OV);
}

/* Commands */

static void user_inhibit(void)
{
  boot(15000, true);
  run_to_on();
  in.cmd_off = true;
  run(10);
  CHECK(!out.en_12v && out.inhibit);
  run(5000);
  CHECK(!out.en_12v);
  in.cmd_on = true;
  run(1100);
  CHECK(out.en_12v && !out.inhibit);
}

static void on_cannot_bypass(void)
{
  boot(12500, false);
  run(3000);
  in.cmd_on = true;
  run(3000);
  CHECK(!out.en_12v);
}

static void on_does_not_clear_a_fault(void)
{
  v12_on = 13500;
  boot(15000, true);
  run(1400);
  in.cmd_on = true;
  run(3000);
  CHECK(out.state == ST_FAULT && !out.en_12v);
}

static void starts_inhibited(void)
{
  boot(15000, true);
  pm_init(&pm, 0, FLT_NONE, true, now);
  run(3000);
  CHECK(out.inhibit && !out.en_12v);
}

/* Watchdog history */

static void wdt_fault(void)
{
  boot_after(3, 15000, true);
  run(2000);
  CHECK(out.state == ST_FAULT && out.fault == FLT_WATCHDOG && !out.en_12v);
  run(70000);
  CHECK(out.fault == FLT_WATCHDOG);
  in.cmd_clear = true;
  step();
  CHECK(out.clear_wdt);
  step();
  CHECK(!out.clear_wdt);
  run(1100);
  CHECK(out.en_12v);
}

static int count_clear_wdt(uint32_t ms)
{
  int count = 0;
  for (uint32_t t = 0; t < ms; t += 10) {
    step();
    count += out.clear_wdt;
  }
  return count;
}

static void wdt_good_60s(void)
{
  boot_after(2, 15000, true);
  CHECK(count_clear_wdt(59000) == 0);
  CHECK(out.en_12v);
  CHECK(count_clear_wdt(11000) == 1);
}

static void wdt_fault_is_not_forgotten(void)
{
  boot_after(3, 15000, true);
  CHECK(count_clear_wdt(70000) == 0);
}

static void fault_survives_a_watchdog_reset(void)
{
  boot(15000, true);
  pm_init(&pm, 1, FLT_12V_OV, false, now);
  run(3000);
  CHECK(out.state == ST_FAULT && out.fault == FLT_12V_OV && !out.en_12v);
  in.cmd_clear = true;
  run(1100);
  CHECK(out.en_12v);
}

int main(void)
{
  static void (*const tests[])(void) = {
      auto_on_pd, auto_on_battery, no_on_below_13v2,
      on_conditions_must_hold_without_a_break, usb_only,
      low_batt_2s, sag_ignored, critical_100ms, pd_clears_low, usb_only_clears_low,
      handover, handover_low, pg_glitch,
      uv_retry_fault, uv_ignored_while_starting,
      uv_detected_after_the_counter_comes_round, retry_resets, ov_latches,
      adc_invalid, fault_survives_init,
      user_inhibit, on_cannot_bypass, on_does_not_clear_a_fault, starts_inhibited,
      wdt_fault, wdt_good_60s, wdt_fault_is_not_forgotten,
      fault_survives_a_watchdog_reset,
  };
  /* The second start makes the millisecond counter wrap during every test. */
  const uint32_t starts[] = {1000, 0xFFFFFE00u};

  for (size_t s = 0; s < sizeof starts / sizeof starts[0]; s++) {
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
      boot_time = starts[s];
      v12_on = 12000;
      tests[i]();
    }
  }
  return 0;
}
