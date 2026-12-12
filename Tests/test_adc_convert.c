#include "adc_convert.h"
#include "ut.h"

int main(void)
{
  CHECK(adc_vdda_mv(1500, 1500) == 3300);
  CHECK(adc_vdda_mv(0, 1500) == 0);
  CHECK(adc_vdda_mv(1, 4095) == UINT16_MAX); /* must not wrap into the valid range */

  CHECK(adc_channel_mv(4095, 3300, 8, 1000) == 26400);
  CHECK(adc_channel_mv(0, 3300, 8, 1000) == 0);
  CHECK(adc_channel_mv(4095, 3300, 8, 990) == 26136);
  CHECK(adc_channel_mv(4095, UINT16_MAX, 8, 1000) == UINT16_MAX);

  CHECK(!adc_vdda_ok(2999));
  CHECK(adc_vdda_ok(3000));
  CHECK(adc_vdda_ok(3600));
  CHECK(!adc_vdda_ok(3601));
  return 0;
}
