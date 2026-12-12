#include "charger.h"

static void drop_oldest_fall(charger_t *c)
{
  for (uint8_t i = 1; i < c->fall_count; i++)
    c->falls[i - 1] = c->falls[i];
  c->fall_count--;
}

static bool is_pulsing(charger_t *c, uint8_t new_falls, uint32_t now)
{
  while (c->fall_count > 0 && (uint32_t)(now - c->falls[0]) >= CHG_PULSE_WINDOW_MS)
    drop_oldest_fall(c);

  if (new_falls > CHG_PULSE_COUNT)
    new_falls = CHG_PULSE_COUNT;
  for (; new_falls > 0; new_falls--) {
    if (c->fall_count == CHG_PULSE_COUNT)
      drop_oldest_fall(c);
    c->falls[c->fall_count++] = now;
  }
  return c->fall_count == CHG_PULSE_COUNT;
}

void charger_init(charger_t *c, uint32_t now)
{
  *c = (charger_t){.level_since = now, .state = CHG_UNKNOWN};
}

charge_state_t charger_update(charger_t *c, bool chrg_low, bool done_low,
                              uint8_t chrg_falls, bool any_edge, uint32_t now)
{
  if (any_edge || chrg_low != c->chrg_low || done_low != c->done_low) {
    c->chrg_low = chrg_low;
    c->done_low = done_low;
    c->level_since = now;
  }

  if (is_pulsing(c, chrg_falls, now))
    c->state = CHG_NO_BATTERY;
  else if ((uint32_t)(now - c->level_since) >= CHG_STABLE_MS)
    c->state = chrg_low ? CHG_CHARGING : done_low ? CHG_DONE : CHG_IDLE;

  return c->state;
}
