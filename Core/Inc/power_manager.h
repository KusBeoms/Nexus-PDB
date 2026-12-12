#ifndef POWER_MANAGER_H
#define POWER_MANAGER_H

#include "pdb_types.h"

typedef struct {
  uint32_t now_ms;
  bool adc_valid;
  uint16_t bt_mv;
  uint16_t v12_mv;
  bool pg_low;
  bool cmd_on;
  bool cmd_off;
  bool cmd_clear;
} pm_input_t;

typedef struct {
  pdb_state_t state;
  pdb_fault_t fault;
  bool en_12v;
  bool pd_good;
  bool inhibit;
  uint8_t retry;
  bool clear_wdt; /* true in one call only: earlier watchdog resets can be forgotten */
} pm_output_t;

/* Counts how long a condition has held without a break. */
typedef struct {
  bool running;
  bool expired;
  uint32_t since;
} pm_timer_t;

typedef struct {
  pdb_fault_t fault;
  bool en_12v;
  bool inhibit;
  bool low_batt;
  uint8_t retry;
  uint32_t boot_ms;
  bool wdt_cleared;
  bool pg_known;
  bool pg_low;
  bool pg_candidate;
  pm_timer_t pg_stable;
  pm_timer_t bt_low;
  pm_timer_t bt_critical;
  pm_timer_t bt_recover;
  pm_timer_t can_turn_on;
  pm_timer_t v12_settle;
  pm_timer_t v12_low;
  pm_timer_t v12_high;
  pm_timer_t v12_good;
} pm_t;

/* wdt_resets: consecutive watchdog resets. fault: latched before a watchdog reset,
   otherwise FLT_NONE. inhibit: start with the 12V output blocked by the user. */
void pm_init(pm_t *pm, uint8_t wdt_resets, pdb_fault_t fault, bool inhibit, uint32_t now_ms);

/* Call every 10ms. out->en_12v is the only decision that may turn the 12V output on. */
void pm_step(pm_t *pm, const pm_input_t *in, pm_output_t *out);

#endif
