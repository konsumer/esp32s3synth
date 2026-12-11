// Setup and test: what a new board needs once, and a check of every part of it. setup_flash puts this firmware's
// CH32V203 firmware on the host board (with its progress on screen); setup_run is the test screen (status, every
// control, the LEDs, audio, MIDI, the LINK header), until DONE.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TONE_SPEAKER 1
#define TONE_OUT_L 2
#define TONE_OUT_R 4

typedef struct {
  const char* lcd;
  bool touch, host, sd;
  uint32_t sd_mb;
  bool* ch32;
  int* ch32_version;
  volatile int* tone;  // TONE_*: test tones the audio callback plays
  volatile float *peak_in, *peak_mic;
} setup_env_t;

// Flashes the CH32V203 (asking to try again if it fails). Returns whether it answers with this firmware's version.
bool setup_flash(setup_env_t* e);
// The test screen, until DONE is tapped.
void setup_run(setup_env_t* e);
// Whether setup's been finished once (saved in NVS).
bool setup_done(void);
// Forgets that it was (setup_run comes up at the next start).
void setup_forget(void);
// Which of its screens is up ("flash", "setup"), or NULL.
extern const char* volatile setup_screen;
