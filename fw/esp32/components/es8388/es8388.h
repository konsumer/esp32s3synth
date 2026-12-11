// The host board's codec (ES8388, I2C 0x10): stereo line in (LIN1/RIN1, through a 6dB pad) and headphone/line out
// (LOUT1/ROUT1). It's the I2S master, on its own 12.288MHz: 48kHz, I2S (Philips), 16-bit words in 32-bit slots
// (BCK = 64fs). The ESP32's I2S port is its slave (audio_start).
#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"

// Sets it up and starts its clocks. False: no host board (it didn't answer).
bool es8388_init(i2c_master_bus_handle_t bus);
// The headphone/line out's level: 0 (-45dB) to 33 (+4.5dB), in 1.5dB steps; 30 is 0dB.
void es8388_volume(int v);
// The line in's gain: 0-8, in 3dB steps (0-24dB).
void es8388_input_gain(int g);
