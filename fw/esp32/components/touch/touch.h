// The screen board's touch panel (FT6336, I2C 0x38), in screen pixels through a calibration: an affine map from the
// panel's own coordinates (x = a*rx + b*ry + c, y = d*rx + e*ry + f), so any turn, mirror or offset is covered.
// Saved in NVS (nvs_flash_init first). Until it's calibrated, a guess from how the display is turned.
#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"

typedef struct {
  float a, b, c, d, e, f;
} touch_cal_t;

// The FT6336 follows 2 fingers at once.
#define TOUCH_MAX 2

typedef struct {
  int x, y;  // screen pixels
  int id;    // the panel's number for it, the same while it stays down (8+: injected)
} touch_point_t;

// w, h: the screen's size; flip: the display turned 180 degrees (lcd_init's). False: no panel answered.
bool touch_init(i2c_master_bus_handle_t bus, int w, int h, bool flip);
// The first finger, in the panel's coordinates. False: no finger.
bool touch_read_raw(int* rx, int* ry);
// Every finger down now (up to max, TOUCH_MAX at most), in screen pixels: how many.
int touch_fingers(touch_point_t* out, int max);
// The first finger, in screen pixels. False: no finger.
bool touch_read(int* x, int* y);
// A calibration saved before (not the guess).
bool touch_calibrated(void);
// A finger that isn't there (for tests: devtools' tap): finger 0 or 1 at x, y (screen) for the next ms. While one is,
// the panel's fingers are left out.
void touch_inject(int finger, int x, int y, int ms);
// The calibration that takes 3 raw points to 3 screen points (not in a line). False: they were in a line.
bool touch_cal_solve(const int sx[3], const int sy[3], const int rx[3], const int ry[3], touch_cal_t* c);
// Uses c from now on; save: and keeps it in NVS.
void touch_cal_set(const touch_cal_t* c, bool save);
