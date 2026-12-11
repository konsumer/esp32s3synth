#include "battery.h"

#include "board.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"

static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t cali;
static adc_channel_t ch;

bool battery_init(void) {
  adc_unit_t unit;
  if (adc_oneshot_io_to_channel(PIN_BATTERY, &unit, &ch) != ESP_OK) {
    return false;
  }
  adc_oneshot_unit_init_cfg_t u = {.unit_id = unit};
  adc_oneshot_chan_cfg_t c = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
  adc_cali_curve_fitting_config_t k = {.unit_id = unit, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
  return adc_oneshot_new_unit(&u, &adc) == ESP_OK && adc_oneshot_config_channel(adc, ch, &c) == ESP_OK &&
         adc_cali_create_scheme_curve_fitting(&k, &cali) == ESP_OK;
}

float battery_volts(void) {
  int sum = 0, raw, mv;
  for (int i = 0; i < 8; i++) {
    if (adc_oneshot_read(adc, ch, &raw) != ESP_OK) {
      return 0;
    }
    sum += raw;
  }
  if (adc_cali_raw_to_voltage(cali, sum / 8, &mv) != ESP_OK) {
    return 0;
  }
  return mv * 2 / 1000.0f;
}

int battery_percent(float v) {
  // a LiPo's curve, roughly: 3.3V empty, 3.7V about half, 4.2V full
  static const float at[] = {3.3f, 3.5f, 3.6f, 3.7f, 3.8f, 3.9f, 4.0f, 4.1f, 4.2f};
  static const int pc[] = {0, 5, 15, 40, 60, 75, 85, 95, 100};
  if (v <= at[0]) {
    return 0;
  }
  for (int i = 1; i < 9; i++) {
    if (v < at[i]) {
      return pc[i - 1] + (int)((v - at[i - 1]) / (at[i] - at[i - 1]) * (pc[i] - pc[i - 1]));
    }
  }
  return 100;
}
