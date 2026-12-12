#include "power_manager.h"
#include "board_config.h"

/* Returns true once condition has been true for ms without a break. The result is
   remembered, so it stays true when the millisecond counter comes round again. */
static bool held(pm_timer_t *timer, bool condition, uint32_t ms, uint32_t now)
{
  if (!condition) {
    *timer = (pm_timer_t){0};
    return false;
  }
  if (!timer->running) {
    timer->running = true;
    timer->since = now;
  }
  if ((uint32_t)(now - timer->since) >= ms)
    timer->expired = true;
  return timer->expired;
}

static void debounce_pg(pm_t *pm, bool pg_low, uint32_t now)
{
  bool unchanged = pm->pg_stable.running && pg_low == pm->pg_candidate;

  if (!unchanged) {
    pm->pg_candidate = pg_low;
    pm->pg_stable = (pm_timer_t){0};
  }
  if (held(&pm->pg_stable, true, PG_DEBOUNCE_MS, now)) {
    pm->pg_low = pg_low;
    pm->pg_known = true;
  }
}

static void apply_commands(pm_t *pm, const pm_input_t *in)
{
  if (in->cmd_on)
    pm->inhibit = false;
  if (in->cmd_off)
    pm->inhibit = true;
  if (in->cmd_clear) {
    pm->fault = FLT_NONE;
    pm->retry = 0;
  }
}

static pdb_state_t current_state(const pm_t *pm, const pm_input_t *in)
{
  if (!in->adc_valid || !pm->pg_known)
    return ST_INIT;
  if (pm->fault != FLT_NONE)
    return ST_FAULT;
  if (pm->pg_low)
    return ST_PD;
  if (in->bt_mv < BT_PRESENT_MV)
    return ST_USB_ONLY;
  return pm->low_batt ? ST_LOW_BATT : ST_BATTERY;
}

static void update_low_batt(pm_t *pm, pdb_state_t state, uint16_t bt_mv, uint32_t now)
{
  bool on_battery = state == ST_BATTERY;
  bool low = held(&pm->bt_low, on_battery && bt_mv < BT_LOW_MV, BT_LOW_MS, now);
  bool critical = held(&pm->bt_critical, on_battery && bt_mv < BT_CRITICAL_MV, BT_CRITICAL_MS, now);
  bool recovered = held(&pm->bt_recover, state == ST_LOW_BATT && bt_mv >= BT_RECOVER_MV,
                        BT_RECOVER_MS, now);

  if (low || critical)
    pm->low_batt = true;
  if (recovered || state == ST_PD || state == ST_USB_ONLY)
    pm->low_batt = false;
}

static void turn_off(pm_t *pm)
{
  pm->en_12v = false;
  pm->can_turn_on = (pm_timer_t){0}; /* this restart is also the delay before a retry */
}

/* Checks the 12V output itself. Does nothing while it is off. */
static void check_output(pm_t *pm, uint16_t v12_mv, uint32_t now)
{
  bool on = pm->en_12v;
  bool settled = held(&pm->v12_settle, on, V12_SETTLE_MS, now);
  bool over = held(&pm->v12_high, on && v12_mv > V12_MAX_MV, V12_OV_MS, now);
  bool under = held(&pm->v12_low, settled && v12_mv < V12_MIN_MV, V12_UV_MS, now);

  if (held(&pm->v12_good, on && v12_mv >= V12_MIN_MV, V12_GOOD_MS, now))
    pm->retry = 0;

  if (over) {
    pm->fault = FLT_12V_OV;
    turn_off(pm);
  } else if (under) {
    pm->retry++;
    if (pm->retry >= V12_MAX_RETRY)
      pm->fault = FLT_12V_UV;
    turn_off(pm);
  }
}

void pm_init(pm_t *pm, uint8_t wdt_resets, pdb_fault_t fault, bool inhibit, uint32_t now_ms)
{
  *pm = (pm_t){.fault = fault, .inhibit = inhibit, .boot_ms = now_ms};
  if (fault == FLT_NONE && wdt_resets >= WDT_MAX_RESETS)
    pm->fault = FLT_WATCHDOG;
}

void pm_step(pm_t *pm, const pm_input_t *in, pm_output_t *out)
{
  uint32_t now = in->now_ms;

  debounce_pg(pm, in->pg_low, now);
  apply_commands(pm, in);
  update_low_batt(pm, current_state(pm, in), in->bt_mv, now);
  if (in->adc_valid)
    check_output(pm, in->v12_mv, now);

  pdb_state_t state = current_state(pm, in);
  bool allowed = (state == ST_PD || state == ST_BATTERY) && !pm->inhibit;

  if (!allowed)
    turn_off(pm);

  bool can_turn_on = allowed && !pm->en_12v && (state == ST_PD || in->bt_mv >= BT_LOW_MV);
  if (held(&pm->can_turn_on, can_turn_on, ON_STABLE_MS, now)) {
    pm->en_12v = true;
    held(&pm->v12_settle, true, V12_SETTLE_MS, now); /* starts counting now */
  }

  bool ran_well = (uint32_t)(now - pm->boot_ms) >= WDT_GOOD_MS && pm->fault != FLT_WATCHDOG;
  bool clear_wdt = in->cmd_clear || (ran_well && !pm->wdt_cleared);
  if (clear_wdt)
    pm->wdt_cleared = true;

  *out = (pm_output_t){
      .state = state,
      .fault = pm->fault,
      .en_12v = pm->en_12v,
      .pd_good = pm->pg_known && pm->pg_low,
      .inhibit = pm->inhibit,
      .retry = pm->retry,
      .clear_wdt = clear_wdt,
  };
}
