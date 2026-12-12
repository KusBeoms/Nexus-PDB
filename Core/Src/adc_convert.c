#include "adc_convert.h"
#include "board_config.h"

#define VREF_CAL_MV  3300u
#define ADC_FULL     4095u

static uint16_t saturate(uint64_t mv)
{
  return (mv > UINT16_MAX) ? UINT16_MAX : (uint16_t)mv;
}

uint16_t adc_vdda_mv(uint16_t vref_raw, uint16_t vref_cal)
{
  if (vref_raw == 0)
    return 0;
  return saturate((uint64_t)VREF_CAL_MV * vref_cal / vref_raw);
}

uint16_t adc_channel_mv(uint16_t raw, uint16_t vdda_mv, uint16_t ratio, uint16_t gain_permille)
{
  const uint64_t divisor = ADC_FULL * 1000u;
  uint64_t scaled = (uint64_t)raw * vdda_mv * ratio * gain_permille;
  return saturate((scaled + divisor / 2) / divisor);
}

bool adc_vdda_ok(uint16_t vdda_mv)
{
  return vdda_mv >= VDDA_MIN_MV && vdda_mv <= VDDA_MAX_MV;
}
