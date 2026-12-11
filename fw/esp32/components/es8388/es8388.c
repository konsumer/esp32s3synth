// From its datasheet (Everest, rev 5.0): the registers by number, the values explained beside them.
#include "es8388.h"

#include "board.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static i2c_master_dev_handle_t dev;

static void wr(uint8_t r, uint8_t v) {
  uint8_t b[2] = {r, v};
  i2c_master_transmit(dev, b, 2, 50);
}

bool es8388_init(i2c_master_bus_handle_t bus) {
  if (i2c_master_probe(bus, I2C_ADDR_ES8388, 50) != ESP_OK) {
    return false;
  }
  i2c_device_config_t d = {
      .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = I2C_ADDR_ES8388, .scl_speed_hz = 400000};
  if (i2c_master_bus_add_device(bus, &d, &dev) != ESP_OK) {
    return false;
  }
  static const uint8_t init[][2] = {
      {25, 0x04},  // DAC control 3: muted
      {1, 0x50},   // chip control 2: analog on (its default is down)
      {2, 0x00},   // chip power: all on
      {8, 0x84},   // master mode, BCK = MCLK/4 (64fs: 32-bit slots)
      {43, 0x80},  // the ADC uses the DAC's LRCK (only DLRCK is wired)
      {0, 0x16},   // chip control 1: same Fs for ADC and DAC, references on, VMID 500k
      {4, 0xC0},   // DAC power: off while it's set up
      {23, 0x18},  // DAC control 1: I2S, 16-bit
      {24, 0x02},  // DAC control 2: single speed, MCLK/256 (48kHz)
      {38, 0x00},  // DAC control 16: LIN1/RIN1 to the mixers (if bypass is on)
      {39, 0x90},  // DAC control 17: the left DAC to the left mixer
      {42, 0x90},  // DAC control 20: the right DAC to the right mixer
      {45, 0x00},  // DAC control 23: 1.5k VREF to the outputs
      {26, 0x00},  // the left DAC's volume: 0dB
      {27, 0x00},  // the right DAC's: 0dB
      {46, 24},    // LOUT1: -9dB (es8388_volume)
      {47, 24},    // ROUT1
      {3, 0xFF},   // ADC power: off while it's set up
      {9, 0x00},   // ADC control 1: PGA 0dB
      {10, 0x00},  // ADC control 2: LIN1, RIN1
      {11, 0x02},  // ADC control 3: stereo
      {12, 0x0C},  // ADC control 4: I2S, 16-bit
      {13, 0x02},  // ADC control 5: single speed, MCLK/256
      {16, 0x00},  // the left ADC's volume: 0dB
      {17, 0x00},  // the right ADC's
      {3, 0x09},   // ADC power: the inputs and ADCs on, no mic bias
      {4, 0x30},   // DAC power: the DACs, LOUT1 and ROUT1 on
      {2, 0xF0},   // chip power: its state machines reset...
      {2, 0x00},   // ...and started
      {25, 0x20},  // DAC control 3: not muted (soft ramp)
  };
  for (int i = 0; i < sizeof init / sizeof init[0]; i++) {
    wr(init[i][0], init[i][1]);
  }
  vTaskDelay(pdMS_TO_TICKS(20));
  return true;
}

void es8388_volume(int v) {
  v = v < 0 ? 0 : v > 33 ? 33
                         : v;
  wr(46, (uint8_t)v);
  wr(47, (uint8_t)v);
}

void es8388_input_gain(int g) {
  g = g < 0 ? 0 : g > 8 ? 8
                        : g;
  wr(9, (uint8_t)(g << 4 | g));
}
