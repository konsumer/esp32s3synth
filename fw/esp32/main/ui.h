// The demo's screen: the host board's controls as they're laid out (lit while pressed), the synth's settings, the
// audio levels, MIDI, and the status line. Touch: play the keys on screen, pick a wave.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hostproto.h"

typedef struct {
  bool host, ch32, sd, touch_cal;
  int ch32_version;
  float battery;
  uint32_t sd_mb;
  const char* lcd;
  uint8_t down[(LINK_SWITCHES + 7) / 8];  // switches down (from the board or the screen)
  uint8_t knob[LINK_KNOBS];               // 0-127
  const char* knob_name[LINK_KNOBS];
  char knob_text[LINK_KNOBS][8];
  int wave;
  float level_in[2], level_mic;  // 0-1
  char midi[4][24];              // the last MIDI messages, newest first
  int voices;
  bool monitor, sync;
} ui_state_t;

void ui_init(int w, int h);
void ui_draw(const ui_state_t* s);
// What a touch at x, y hits: a key (its switch id), a wave (100 + wave), the monitor (200) or sync (201) toggle,
// SETUP (300), or -1.
int ui_hit(int x, int y);
// The 3-point touch calibration, full screen (blocks until it's done).
void ui_calibrate(void);

// For other screens (setup.c): draw with gfx, then ui_present sends what changed. ui_x/ui_y scale from the 320x240
// layout grid to the screen.
void ui_present(void);
// The screen as drawn (lcd_width x lcd_height RGB565): for devtools' screenshot.
const uint16_t* ui_pixels(void);
// How long the last frame took to send (microseconds): for devtools' status.
int ui_send_us(void);
int ui_x(int v);
int ui_y(int v);
void ui_button(int x, int y, int w, int h, const char* label, bool on);
// Which of n buttons (x, y, w, h each) a touch at px, py is for: the one it's in, else the nearest within a margin
// (fingers are bigger than buttons); a button at the screen's edge reaches it. -1: none.
int ui_pick(int px, int py, const int (*box)[4], int n);
void ui_meter(int x, int y, int w, const char* label, float v);  // a label, then a level bar (0-1), w wide in all
