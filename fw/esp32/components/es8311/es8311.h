// The screen board's codec (ES8311, I2C 0x18): its speaker (through the amp: PIN_AMP_EN) and its mic. The ESP32 is its
// I2S master: MCLK 256 x 48kHz, I2S (Philips), 16-bit. Mono: its DAC plays the left channel, its ADC is on both.
#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"

// Sets it up (the clocks should be running: audio_start first). False: it didn't answer.
bool es8311_init(i2c_master_bus_handle_t bus);
// The output's volume: 0 (muted), 1-100 (-48dB to +12dB).
void es8311_volume(int v);
// The mic's gain: 0-10, in 3dB steps (0-30dB).
void es8311_mic_gain(int g);
// A register's value (for a look inside: devtools' audio), or -1.
int es8311_reg(uint8_t r);
