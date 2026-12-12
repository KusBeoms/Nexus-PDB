#ifndef ADC_MONITOR_H
#define ADC_MONITOR_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  bool valid; /* the voltages mean nothing unless this is true */
  uint16_t bt_mv;
  uint16_t v12_mv;
  uint16_t v5_mv;
  uint16_t vdda_mv;
} adc_reading_t;

/* Call from the main loop. Starts a conversion of all channels every 5ms. */
void adc_monitor_task(uint32_t now);

/* Average of the latest four conversions. */
void adc_monitor_get(uint32_t now, adc_reading_t *out);

#endif
