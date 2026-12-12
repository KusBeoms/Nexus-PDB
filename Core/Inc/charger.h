#ifndef CHARGER_H
#define CHARGER_H

#include "board_config.h"
#include "pdb_types.h"

typedef struct {
  uint32_t falls[CHG_PULSE_COUNT]; /* times of the latest CHRG falls, oldest first */
  uint8_t fall_count;
  bool chrg_low;
  bool done_low;
  uint32_t level_since;
  charge_state_t state;
} charger_t;

void charger_init(charger_t *c, uint32_t now);

/* chrg_falls: CHRG falling edges since the previous call.
   any_edge: whether either pin changed since the previous call. */
charge_state_t charger_update(charger_t *c, bool chrg_low, bool done_low,
                              uint8_t chrg_falls, bool any_edge, uint32_t now);

#endif
