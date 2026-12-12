#include "charger.h"
#include "ut.h"

static charger_t c;
static uint32_t now;

static void restart(uint32_t start)
{
  now = start;
  charger_init(&c, now);
}

/* Calls charger_update every 10ms for ms. falls and edge go to the first call only. */
static charge_state_t step(bool chrg_low, bool done_low, uint8_t falls, bool edge, uint32_t ms)
{
  charge_state_t state = CHG_UNKNOWN;
  for (uint32_t t = 0; t < ms; t += 10) {
    state = charger_update(&c, chrg_low, done_low, t == 0 ? falls : 0, t == 0 && edge, now);
    now += 10;
  }
  return state;
}

static void levels_need_200ms(void)
{
  CHECK(step(1, 0, 0, 0, 190) == CHG_UNKNOWN);
  CHECK(step(1, 0, 0, 0, 20) == CHG_CHARGING);
  CHECK(step(0, 1, 0, 1, 190) == CHG_CHARGING); /* keeps the last state until confirmed */
  CHECK(step(0, 1, 0, 0, 20) == CHG_DONE);
  CHECK(step(0, 0, 0, 1, 220) == CHG_IDLE);
}

static void pulses_mean_no_battery(void)
{
  step(0, 1, 1, 1, 100);
  step(0, 1, 1, 1, 100);
  CHECK(step(0, 1, 1, 1, 10) == CHG_NO_BATTERY);
  CHECK(step(0, 1, 0, 0, 2100) == CHG_DONE);
}

static void slow_falls_are_not_pulses(void)
{
  step(0, 1, 1, 1, 1100);
  step(0, 1, 1, 1, 1100);
  CHECK(step(0, 1, 1, 1, 300) == CHG_DONE);
}

static void hidden_edge_restarts_the_timer(void)
{
  step(1, 0, 0, 0, 150);
  step(1, 0, 0, 1, 10);
  CHECK(step(1, 0, 0, 0, 150) == CHG_UNKNOWN);
}

int main(void)
{
  const uint32_t starts[] = {0, UINT32_MAX - 150}; /* the second wraps during the test */
  for (int i = 0; i < 2; i++) {
    restart(starts[i]);
    levels_need_200ms();
    restart(starts[i]);
    pulses_mean_no_battery();
    restart(starts[i]);
    slow_falls_are_not_pulses();
    restart(starts[i]);
    hidden_edge_restarts_the_timer();
  }
  return 0;
}
