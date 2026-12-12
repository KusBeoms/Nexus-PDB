#include "led.h"

static bool blink(uint32_t now, uint32_t period, uint32_t lit)
{
  return now % period < lit;
}

static bool blink_1hz(uint32_t now)
{
  return blink(now, 1000, 500);
}

static bool power_led(const pdb_status_t *s, uint32_t now)
{
  uint32_t t = now % 3000;

  switch (s->state) {
    case ST_PD:
      return s->charge != CHG_CHARGING || blink_1hz(now);
    case ST_BATTERY:
      return t < 100;
    case ST_LOW_BATT:
      return t < 100 || (t >= 300 && t < 400);
    case ST_FAULT:
      return s->pd_good;
    default:
      return false;
  }
}

led_out_t led_pattern(const pdb_status_t *s, uint32_t now_ms)
{
  led_out_t out = {.led_12v = s->en_12v, .led_power = power_led(s, now_ms)};

  if (s->fault != FLT_NONE)
    out.led_12v = blink(now_ms, 200, 100);
  else if (s->inhibit)
    out.led_12v = blink_1hz(now_ms);
  return out;
}
