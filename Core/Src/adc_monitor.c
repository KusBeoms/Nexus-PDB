#include "adc_monitor.h"

#include "adc_convert.h"
#include "board_config.h"
#include "main.h"
#include "stm32f4xx_ll_adc.h"

#define PERIOD_MS 5u
#define AVERAGE   4u

enum { CH_BT, CH_12V, CH_5V, CH_VREFINT, CHANNELS }; /* ADC ranks 1 to 4 */

extern ADC_HandleTypeDef hadc1;

static volatile uint16_t dma_buf[CHANNELS];

/* Written by the DMA interrupt. */
static volatile uint16_t samples[AVERAGE][CHANNELS];
static volatile uint8_t next_sample;
static volatile uint8_t sample_count;
static volatile uint32_t sample_ms;

void adc_monitor_task(uint32_t now)
{
  static uint32_t last_start;

  if ((uint32_t)(now - last_start) < PERIOD_MS)
    return;
  last_start = now;

  /* DMA requests stop after every sequence, so each one needs a full restart.
     If this fails the samples get old and the reading becomes invalid. */
  HAL_ADC_Stop_DMA(&hadc1);
  HAL_ADC_Start_DMA(&hadc1, (uint32_t *)dma_buf, CHANNELS);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
  (void)hadc;
  for (uint8_t ch = 0; ch < CHANNELS; ch++)
    samples[next_sample][ch] = dma_buf[ch];
  next_sample = (next_sample + 1u) % AVERAGE;
  if (sample_count < AVERAGE)
    sample_count++;
  sample_ms = HAL_GetTick();
}

void adc_monitor_get(uint32_t now, adc_reading_t *out)
{
  uint32_t sum[CHANNELS] = {0};
  uint16_t raw[CHANNELS];

  *out = (adc_reading_t){0};

  HAL_NVIC_DisableIRQ(DMA2_Stream0_IRQn);
  /* now may have been read just before the latest sample, hence the signed compare */
  if ((int32_t)(now - sample_ms) >= (int32_t)ADC_STALE_MS)
    sample_count = 0; /* start again instead of averaging old samples with new ones */
  bool complete = sample_count == AVERAGE;
  for (uint8_t i = 0; i < AVERAGE; i++)
    for (uint8_t ch = 0; ch < CHANNELS; ch++)
      sum[ch] += samples[i][ch];
  HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);

  if (!complete)
    return;

  for (uint8_t ch = 0; ch < CHANNELS; ch++)
    raw[ch] = (uint16_t)((sum[ch] + AVERAGE / 2u) / AVERAGE);

  uint16_t vdda = adc_vdda_mv(raw[CH_VREFINT], *VREFINT_CAL_ADDR);
  out->valid = adc_vdda_ok(vdda);
  out->vdda_mv = vdda;
  out->bt_mv = adc_channel_mv(raw[CH_BT], vdda, RATIO_BT, GAIN_BT);
  out->v12_mv = adc_channel_mv(raw[CH_12V], vdda, RATIO_12V, GAIN_12V);
  out->v5_mv = adc_channel_mv(raw[CH_5V], vdda, RATIO_5V, GAIN_5V);
}
