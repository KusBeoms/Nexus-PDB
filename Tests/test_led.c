#include "led.h"
#include "ut.h"

static bool led_12v(pdb_status_t s, uint32_t now)
{
  return led_pattern(&s, now).led_12v;
}

static bool led_power(pdb_status_t s, uint32_t now)
{
  return led_pattern(&s, now).led_power;
}

static void test_12v_led(void)
{
  pdb_status_t on = {.state = ST_PD, .en_12v = true};
  CHECK(led_12v(on, 0) && led_12v(on, 700));

  pdb_status_t off = {.state = ST_PD};
  CHECK(!led_12v(off, 0) && !led_12v(off, 700));

  pdb_status_t inhibit = {.state = ST_PD, .inhibit = true};
  CHECK(led_12v(inhibit, 499) && !led_12v(inhibit, 500));

  pdb_status_t fault = {.state = ST_FAULT, .fault = FLT_12V_UV, .inhibit = true};
  CHECK(led_12v(fault, 99) && !led_12v(fault, 100) && led_12v(fault, 200));
}

static void test_power_led(void)
{
  pdb_status_t charging = {.state = ST_PD, .charge = CHG_CHARGING};
  CHECK(led_power(charging, 499) && !led_power(charging, 500));

  pdb_status_t done = {.state = ST_PD, .charge = CHG_DONE};
  CHECK(led_power(done, 0) && led_power(done, 500));

  pdb_status_t battery = {.state = ST_BATTERY};
  CHECK(led_power(battery, 99) && !led_power(battery, 100));
  CHECK(!led_power(battery, 350) && led_power(battery, 3000));

  pdb_status_t low = {.state = ST_LOW_BATT};
  CHECK(led_power(low, 99) && !led_power(low, 200));
  CHECK(led_power(low, 350) && !led_power(low, 400));

  pdb_status_t usb = {.state = ST_USB_ONLY}, init = {.state = ST_INIT};
  CHECK(!led_power(usb, 0) && !led_power(init, 0));

  pdb_status_t fault = {.state = ST_FAULT, .fault = FLT_12V_UV};
  CHECK(!led_power(fault, 0));
  fault.pd_good = true;
  CHECK(led_power(fault, 0) && led_power(fault, 500));
}

int main(void)
{
  test_12v_led();
  test_power_led();
  return 0;
}
