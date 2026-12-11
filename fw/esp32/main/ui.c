#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gfx.h"
#include "lcd.h"
#include "touch.h"

// laid out on a 320x240 grid, scaled to the screen (480x320: 1.5 across, 1.33 down)
static int W, H;
static gfx_surface_t screen;
#define X(v) ((v) * W / 320)
#define Y(v) ((v) * H / 240)

static const char* WAVES[] = {"SIN", "TRI", "SAW", "SQR"};

// the keys: semitones from F; black if it's F# G# A# C# D#
static bool black(int n) {
  int s = n % 12;
  return s == 1 || s == 3 || s == 5 || s == 8 || s == 10;
}

// a key's box on screen (the white keys 20 wide along the bottom, the black ones over their gaps)
static void key_box(int n, int* x, int* y, int* w, int* h) {
  int white = 0;
  for (int i = 0; i < n; i++) {
    white += !black(i);
  }
  if (black(n)) {
    *x = X(white * 20 - 7);
    *y = Y(150);
    *w = X(14);
    *h = Y(50);
  } else {
    *x = X(white * 20);
    *y = Y(150);
    *w = X(20) - 1;
    *h = Y(88);
  }
}

static void wave_box(int i, int* x, int* y, int* w, int* h) {
  *x = X(2 + i * 39);
  *y = Y(18);
  *w = X(36);
  *h = Y(16);
}

static void toggle_box(int i, int* x, int* y, int* w, int* h) {
  *x = X(2 + i * 78);
  *y = Y(70);
  *w = X(74);
  *h = Y(14);
}

static bool in(int px, int py, int x, int y, int w, int h) {
  return px >= x && py >= y && px < x + w && py < y + h;
}

// What the panel shows now: each frame is compared with it, and only what changed is sent (a whole frame takes
// about 60ms over SPI on the 4"; a key lighting up, well under 1)
static uint16_t* shown;
static int64_t send_us;
#define BAND 8  // rows compared and sent together

static void send(void) {
  int x, y, w, h;
  if (!gfx_dirty(&screen, &x, &y, &w, &h)) {
    return;
  }
  int64_t t0 = esp_timer_get_time();
  if (!shown) {
    lcd_draw(x, y, w, h, screen.px + y * screen.w + x, screen.w);
  } else {
    for (int b = y - y % BAND; b < y + h; b += BAND) {
      int rows = b + BAND <= H ? BAND : H - b, x0 = W, x1 = -1;
      for (int r = b; r < b + rows; r++) {
        const uint16_t *p = screen.px + r * W, *q = shown + r * W;
        int i = x, j = x + w - 1;
        while (i <= j && p[i] == q[i]) {
          i++;
        }
        while (j >= i && p[j] == q[j]) {
          j--;
        }
        if (i <= j) {
          x0 = i < x0 ? i : x0;
          x1 = j > x1 ? j : x1;
        }
      }
      if (x1 >= x0) {
        lcd_draw(x0, b, x1 - x0 + 1, rows, screen.px + b * W + x0, W);
        for (int r = b; r < b + rows; r++) {
          memcpy(shown + r * W + x0, screen.px + r * W + x0, (x1 - x0 + 1) * 2);
        }
      }
    }
  }
  send_us = esp_timer_get_time() - t0;
}

int ui_send_us(void) {
  return (int)send_us;
}

void ui_init(int w, int h) {
  W = w;
  H = h;
  gfx_surface_init(&screen, w, h);
  gfx_target(&screen);
  shown = heap_caps_malloc(w * h * 2, MALLOC_CAP_SPIRAM);  // (none: every change sent whole, as before)
  if (shown) {
    gfx_clear(BLACK);
    lcd_draw(0, 0, w, h, screen.px, w);
    memcpy(shown, screen.px, w * h * 2);
    int x, y, ww, hh;
    gfx_dirty(&screen, &x, &y, &ww, &hh);
  }
}

static bool is_down(const ui_state_t* s, int id) {
  return s->down[id / 8] >> (id % 8) & 1;
}

void ui_meter(int x, int y, int w, const char* label, float v) {
  gfx_text(x, y, label, 1, GRAY);
  int bx = x + X(38), bw = w - X(38) - 2, fill = (int)(fminf(v, 1) * bw);
  gfx_rect(bx, y, bw + 2, 7, GRAY);
  gfx_fill_rect(bx + 1, y + 1, fill, 5, v > 0.9f ? RED : v > 0.5f ? YELLOW
                                                                  : GREEN);
}

const uint16_t* ui_pixels(void) {
  return shown ? shown : screen.px;  // (what the panel shows: not a frame half drawn)
}

void ui_present(void) {
  send();
}

int ui_x(int v) {
  return X(v);
}

int ui_y(int v) {
  return Y(v);
}

static void setup_box(int* x, int* y, int* w, int* h) {
  *x = W - X(50);
  *y = 0;
  *w = X(50);
  *h = Y(16);
}

// how far outside a button a touch still counts (a fingertip is 50 or more pixels across; buttons are smaller)
#define SLOP X(12)

int ui_pick(int px, int py, const int (*box)[4], int n) {
  int best = -1, best_d = SLOP * SLOP + 1;
  for (int i = 0; i < n; i++) {
    int x0 = box[i][0], y0 = box[i][1], x1 = x0 + box[i][2], y1 = y0 + box[i][3];
    // a button at the screen's edge goes on to it (the panel reads a little inward there)
    x0 = x0 <= SLOP ? 0 : x0;
    y0 = y0 <= SLOP ? 0 : y0;
    x1 = x1 >= W - SLOP ? W : x1;
    y1 = y1 >= H - SLOP ? H : y1;
    int dx = px < x0 ? x0 - px : px >= x1 ? px - x1 + 1
                                          : 0,
        dy = py < y0 ? y0 - py : py >= y1 ? py - y1 + 1
                                          : 0;
    int d = dx * dx + dy * dy;  // (0 inside it)
    if (d < best_d) {
      best = i;
      best_d = d;
    }
  }
  return best;
}

void ui_button(int x, int y, int w, int h, const char* label, bool on) {
  gfx_round_rect(x, y, w, h, 3, on ? ORANGE : DARK, true);
  gfx_text(x + (w - gfx_text_width(label, 1)) / 2, y + (h - 7) / 2, label, 1, on ? BLACK : WHITE);
}

void ui_draw(const ui_state_t* s) {
  int x, y, w, h;
  gfx_clear(BLACK);

  // the status line
  char st[96];
  snprintf(st, sizeof st, "%s  %s  CH32 %s  SD %s  %.2fV", s->lcd, s->host ? "HOST" : "no host",
           s->ch32 ? "ok" : "--", s->sd ? "ok" : "--", s->battery);
  gfx_text(2, 3, st, 1, CYAN);
  setup_box(&x, &y, &w, &h);
  ui_button(x, y, w, h, "SETUP", false);

  // the synth: waves, levels, toggles, MIDI
  for (int i = 0; i < 4; i++) {
    wave_box(i, &x, &y, &w, &h);
    ui_button(x, y, w, h, WAVES[i], s->wave == i);
  }
  ui_meter(X(2), Y(38), X(152), "IN L", s->level_in[0]);
  ui_meter(X(2), Y(48), X(152), "IN R", s->level_in[1]);
  ui_meter(X(2), Y(58), X(152), "MIC", s->level_mic);
  toggle_box(0, &x, &y, &w, &h);
  ui_button(x, y, w, h, "MONITOR IN", s->monitor);
  toggle_box(1, &x, &y, &w, &h);
  ui_button(x, y, w, h, "SYNC OUT", s->sync);
  gfx_text(X(2), Y(90), "MIDI", 1, GRAY);
  for (int i = 0; i < 4; i++) {
    gfx_text(X(32), Y(90 + i * 10), s->midi[i], 1, i ? GRAY : WHITE);
  }
  gfx_printf(X(2), Y(134), 1, GRAY, "voices %d", s->voices);

  // the knobs: a dial each (lit while pushed), its setting below
  for (int k = 0; k < LINK_KNOBS; k++) {
    int cx = X(184 + 38 * (k % 4)), cy = Y(32 + 38 * (k / 4)), r = Y(11);
    bool d = is_down(s, LINK_SW_KNOB(k));
    gfx_circle(cx, cy, r, d ? ORANGE : DARK, true);
    gfx_circle(cx, cy, r, GRAY, false);
    float a = (s->knob[k] / 127.0f * 300 - 150) * 3.14159f / 180;
    gfx_line(cx, cy, cx + (int)(sinf(a) * r), cy - (int)(cosf(a) * r), WHITE);
    const char* t = s->knob_text[k][0] ? s->knob_text[k] : s->knob_name[k];
    gfx_text(cx - gfx_text_width(t, 1) / 2, cy + r + 2, t, 1, GRAY);
  }

  // the buttons A-N, in two rows
  for (int b = 0; b < 14; b++) {
    char l[2] = {(char)('A' + b), 0};
    x = X(166 + 21 * (b % 7));
    y = Y(110 + 18 * (b / 7));
    ui_button(x, y, X(18), Y(14), l, is_down(s, LINK_SW_BUTTON(b)));
  }

  // the keys: white, then black over them
  for (int pass = 0; pass < 2; pass++) {
    for (int n = 0; n < 27; n++) {
      if (black(n) != pass) {
        continue;
      }
      key_box(n, &x, &y, &w, &h);
      bool d = is_down(s, LINK_SW_KEY(n));
      gfx_fill_rect(x, y, w, h, d ? ORANGE : pass ? RGB(30, 30, 30)
                                                  : WHITE);
      if (!pass) {
        gfx_rect(x, y, w, h, GRAY);
      }
    }
  }
  send();
}

int ui_hit(int px, int py) {
  int x, y, w, h;
  for (int pass = 1; pass >= 0; pass--) {  // (black keys first: they're on top)
    for (int n = 0; n < 27; n++) {
      key_box(n, &x, &y, &w, &h);
      if (black(n) == pass && in(px, py, x, y, w, h)) {
        return LINK_SW_KEY(n);
      }
    }
  }
  // the buttons: the nearest, within SLOP (the keys above are exact: they're big, and side by side)
  int box[7][4], id[7], n = 0;
  setup_box(&box[n][0], &box[n][1], &box[n][2], &box[n][3]);
  id[n++] = 300;
  for (int i = 0; i < 4; i++) {
    wave_box(i, &box[n][0], &box[n][1], &box[n][2], &box[n][3]);
    id[n++] = 100 + i;
  }
  for (int i = 0; i < 2; i++) {
    toggle_box(i, &box[n][0], &box[n][1], &box[n][2], &box[n][3]);
    id[n++] = 200 + i;
  }
  int i = ui_pick(px, py, box, n);
  return i < 0 ? -1 : id[i];
}

// waits for a touch and its release: the raw point (the middle of what was read while it was held)
static void raw_tap(int* rx, int* ry) {
  int x, y, sx = 0, sy = 0, n = 0;
  touch_wait_up();  // (the last target's finger, or the one that opened this)
  while (!touch_read_raw(&x, &y)) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  vTaskDelay(pdMS_TO_TICKS(50));  // (settled)
  while (touch_read_raw(&x, &y)) {
    if (n < 64) {
      sx += x;
      sy += y;
      n++;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  *rx = n ? sx / n : x;
  *ry = n ? sy / n : y;
}

static void cross(int x, int y, color_t c) {
  gfx_hline(x - 10, y, 21, c);
  gfx_vline(x, y - 10, 21, c);
  gfx_circle(x, y, 4, c, false);
}

// 5 targets: near each corner (so the edges are between targets, not past them) and the middle; fitted together
#define CAL_IN 20  // the corners' targets, this far in from the edges
#define CAL_N 5
#define CAL_WORST 8  // a tap further than this off the fit (pixels): do them again

void ui_calibrate(void) {
  int sx[CAL_N] = {CAL_IN, W - 1 - CAL_IN, W - 1 - CAL_IN, CAL_IN, W / 2},
      sy[CAL_N] = {CAL_IN, CAL_IN, H - 1 - CAL_IN, H - 1 - CAL_IN, H / 2}, rx[CAL_N], ry[CAL_N];
  const char* note = NULL;
  for (;;) {
    for (int i = 0; i < CAL_N; i++) {
      gfx_clear(BLACK);
      const char* t = "Touch the center of the cross (a stylus is best)";
      gfx_text((W - gfx_text_width(t, 1)) / 2, H / 2 - 30, t, 1, WHITE);
      gfx_printf((W - 6 * 3) / 2, H / 2 - 16, 1, GRAY, "%d/%d", i + 1, CAL_N);
      if (note) {
        gfx_text((W - gfx_text_width(note, 1)) / 2, H / 2 + 24, note, 1, ORANGE);
      }
      cross(sx[i], sy[i], YELLOW);
      send();
      raw_tap(&rx[i], &ry[i]);
    }
    touch_cal_t c;
    float worst;
    if (touch_cal_fit(sx, sy, rx, ry, CAL_N, &c, &worst) && worst <= CAL_WORST) {
      ESP_LOGI("ui", "touch calibrated: worst tap %.1f px off", worst);
      touch_cal_set(&c, true);
      break;
    }
    note = "One tap was off: again, please";
  }
  // a check: draw where it's touched for a moment
  gfx_clear(BLACK);
  gfx_text(4, 4, "Saved. Draw on it to check", 1, GREEN);
  send();
  TickType_t end = xTaskGetTickCount() + pdMS_TO_TICKS(8000);
  while (xTaskGetTickCount() < end) {
    int x, y;
    if (touch_read(&x, &y)) {
      gfx_circle(x, y, 2, CYAN, true);
      send();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
