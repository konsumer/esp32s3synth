// Audio in and out, 48kHz stereo 16-bit, in blocks of AUDIO_BLOCK frames: the screen board's ES8311 (its speaker and
// mic; the ESP32 its I2S master on I2S0) and the host board's ES8388 (line in, headphone/line out; its I2S master,
// the ESP32 its slave on I2S1). Each runs its own task on its own clock (they aren't in step), calling the callback
// with its input and the output to fill.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define AUDIO_RATE 48000
#define AUDIO_BLOCK 64  // frames: 1.3ms

typedef enum { AUDIO_ONBOARD,
               AUDIO_HOST } audio_dev_t;

// in and out: frames x 2 samples (left, right). Runs in the device's task (core 1, high priority): don't block.
typedef void (*audio_cb_t)(audio_dev_t dev, const int16_t* in, int16_t* out, int frames, void* user);

// Starts the device's I2S and its task. The ES8311's clocks come from here, so start AUDIO_ONBOARD before
// es8311_init; the ES8388 makes its own, so es8388_init first. False: it didn't start.
bool audio_start(audio_dev_t dev, audio_cb_t cb, void* user);
