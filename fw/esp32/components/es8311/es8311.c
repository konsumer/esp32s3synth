// The register settings are Espressif's (esp_codec_dev's es8311 driver, Apache-2.0), for MCLK = 256fs as a slave.
#include "es8311.h"

#include "board.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static i2c_master_dev_handle_t dev;

static void wr(uint8_t r, uint8_t v) {
  uint8_t b[2] = {r, v};
  i2c_master_transmit(dev, b, 2, 50);
}

bool es8311_init(i2c_master_bus_handle_t bus) {
  if (i2c_master_probe(bus, I2C_ADDR_ES8311, 50) != ESP_OK) {
    return false;
  }
  i2c_device_config_t d = {
      .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = I2C_ADDR_ES8311, .scl_speed_hz = 400000};
  if (i2c_master_bus_add_device(bus, &d, &dev) != ESP_OK) {
    return false;
  }
  static const uint8_t init[][2] = {
      {0x00, 0x1F},
      {0x00, 0x00},
      {0x00, 0x80},  // reset, then on (a slave)
      {0x01, 0x3F},  // every clock on, MCLK from its pin
      {0x02, 0x00},
      {0x03, 0x10},
      {0x04, 0x10},
      {0x05, 0x00},
      {0x06, 0x03},
      {0x07, 0x00},
      {0x08, 0xFF},  // 256fs
      {0x09, 0x0C},
      {0x0A, 0x0C},  // the DAC's and the ADC's serial ports: I2S, 16-bit
      {0x0B, 0x00},
      {0x0C, 0x00},
      {0x10, 0x1F},
      {0x11, 0x7F},  // power up
      {0x0D, 0x01},
      {0x0E, 0x02},
      {0x12, 0x00},
      {0x13, 0x10},  // analog, the ADC's PGA, the DAC, the output driver
      {0x14, 0x1A},  // the analog mic in (MIC1), its PGA +30dB
      {0x15, 0x40},
      {0x16, 0x24},
      {0x17, 0xBF},
      {0x1B, 0x0A},
      {0x1C, 0x6A},  // the ADC: ramp, gain, volume 0dB, filter
      {0x37, 0x08},
      {0x32, 0xBF},
      {0x31, 0x00},
      {0x45, 0x00},  // the DAC: no EQ, 0dB, not muted
  };
  for (int i = 0; i < sizeof init / sizeof init[0]; i++) {
    wr(init[i][0], init[i][1]);
    if (i == 0) {
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
  return true;
}

int es8311_reg(uint8_t r) {
  uint8_t v;
  return dev && i2c_master_transmit_receive(dev, &r, 1, &v, 1, 50) == ESP_OK ? v : -1;
}

void es8311_volume(int v) {
  v = v < 0 ? 0 : v > 100 ? 100
                          : v;
  // 0.5dB steps (0xBF: 0dB): 1-100 over -48dB to +12dB, the part of its range a speaker can use; 0, muted
  wr(0x32, (uint8_t)(v ? 0x5F + v * (0xD7 - 0x5F) / 100 : 0));
}

void es8311_mic_gain(int g) {
  g = g < 0 ? 0 : g > 10 ? 10
                         : g;
  wr(0x14, (uint8_t)(0x10 | g));
}
