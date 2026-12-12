#ifndef ADC_CONVERT_H
#define ADC_CONVERT_H

#include <stdbool.h>
#include <stdint.h>

/* MCU supply from the internal reference. vref_cal is the factory reading at 3.3V.
   Returns 0 when there is no reading. */
uint16_t adc_vdda_mv(uint16_t vref_raw, uint16_t vref_cal);

/* Voltage before the divider. ratio is the divider ratio, gain_permille the calibration. */
uint16_t adc_channel_mv(uint16_t raw, uint16_t vdda_mv, uint16_t ratio, uint16_t gain_permille);

bool adc_vdda_ok(uint16_t vdda_mv);

#endif
