#ifndef LED_H
#define LED_H

#include "pdb_types.h"

typedef struct {
  bool led_12v;   /* LED_PB0, true = lit */
  bool led_power; /* LED_PB1, true = lit */
} led_out_t;

led_out_t led_pattern(const pdb_status_t *s, uint32_t now_ms);

#endif
