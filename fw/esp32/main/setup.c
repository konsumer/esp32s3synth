#include "setup.h"

#include <stdio.h>
#include <string.h>

#include "battery.h"
#include "board.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "gfx.h"
#include "lcd.h"
#include "link.h"
#include "midi.h"
#include "nvs.h"
#include "touch.h"
#include "ui.h"

#define X(v) ui_x(v)
#define Y(v) ui_y(v)

static bool in(int px, int py, int x, int y, int w, int h) {
  return px >= x && py >= y && px < x + w && py < y + h;
}

// waits for a tap on one of n boxes (x, y, w, h each): its number; or -1 if BOOT was pressed
static int wait_tap(const int (*box)[4], int n) {
  for (;;) {
    int x, y;
    if (!gpio_get_level(PIN_BOOT)) {
      return -1;
    }
    if (touch_read(&x, &y)) {
      for (int i = 0; i < n; i++) {
        if (in(x, y, box[i][0], box[i][1], box[i][2], box[i][3])) {
          while (touch_read(&x, &y)) {
            vTaskDelay(pdMS_TO_TICKS(10));
          }
          return i;
        }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

bool setup_done(void) {
  nvs_handle_t n;
  uint8_t v = 0;
  if (nvs_open("setup", NVS_READONLY, &n) == ESP_OK) {
    nvs_get_u8(n, "done", &v);
    nvs_close(n);
  }
  return v;
}

void setup_forget(void) {
  nvs_handle_t n;
  if (nvs_open("setup", NVS_READWRITE, &n) == ESP_OK) {
    nvs_erase_key(n, "done");
    nvs_commit(n);
    nvs_close(n);
  }
}

static void set_done(void) {
  nvs_handle_t n;
  if (nvs_open("setup", NVS_READWRITE, &n) == ESP_OK) {
    nvs_set_u8(n, "done", 1);
    nvs_commit(n);
    nvs_close(n);
  }
}

// ------------------------------------------------------------------------------------------- flashing ---

static void flash_screen(int percent, const char* what) {
  int W = lcd_width();
  gfx_clear(BLACK);
  gfx_text(X(8), Y(10), "HOST BOARD SETUP", 2, CYAN);
  gfx_printf(X(8), Y(40), 1, WHITE, "Programming the CH32V203 (firmware v%d)", LINK_FW_VERSION);
  gfx_text(X(8), Y(52), "over the cable: a few seconds. Don't unplug it.", 1, GRAY);
  if (percent >= 0) {
    gfx_rect(X(8), Y(80), W - X(16), Y(16), GRAY);
    gfx_fill_rect(X(8) + 2, Y(80) + 2, (W - X(16) - 4) * percent / 100, Y(16) - 4, GREEN);
    gfx_printf(X(8), Y(104), 1, WHITE, "%d%%  %s", percent, what);
  }
  ui_present();
}

static void progress(int percent, const char* what) {
  flash_screen(percent, what);
}

const char* volatile setup_screen;

bool setup_flash(setup_env_t* e) {
  const char* was = setup_screen;
  setup_screen = "flash";
  for (;;) {
    flash_screen(0, "starting");
    ch32_flash_progress(progress);
    bool ok = ch32_have_firmware() && ch32_flash(NULL, 0);
    ch32_flash_progress(NULL);
    *e->ch32 = link_start(false) && link_version() == LINK_FW_VERSION;
    *e->ch32_version = link_version();
    if (ok && *e->ch32) {
      flash_screen(100, "done: it answers");
      vTaskDelay(pdMS_TO_TICKS(800));
      setup_screen = was;
      return true;
    }
    // it failed: why, and what to do
    int W = lcd_width();
    gfx_clear(BLACK);
    gfx_text(X(8), Y(10), "HOST BOARD SETUP", 2, CYAN);
    gfx_text(X(8), Y(40), "Programming the CH32V203 failed:", 1, RED);
    gfx_text(X(8), Y(52), !ch32_have_firmware() ? "this firmware has none for it (build fw/ch32 first)" : ch32_flash_error()[0] ? ch32_flash_error()
                                                                                                                                : "it doesn't answer after",
             1, WHITE);
    gfx_text(X(8), Y(70), "Check the I/O cable (J2), straight, pin 1 to pin 1.", 1, GRAY);
    gfx_text(X(8), Y(80), "If it still fails: a WCH-LinkE on J7, then fw/ch32's", 1, GRAY);
    gfx_text(X(8), Y(90), "pio run -t upload.", 1, GRAY);
    int box[2][4] = {{X(8), Y(120), X(140), Y(30)}, {W - X(148), Y(120), X(140), Y(30)}};
    ui_button(box[0][0], box[0][1], box[0][2], box[0][3], "TRY AGAIN", true);
    ui_button(box[1][0], box[1][1], box[1][2], box[1][3], "SKIP (BOOT)", false);
    ui_present();
    if (wait_tap(box, 2) != 0) {
      setup_screen = was;
      return false;
    }
  }
}

// ------------------------------------------------------------------------------------------- the test ---

typedef struct {
  bool left[LINK_KNOBS], right[LINK_KNOBS], pressed[LINK_SWITCHES], down[LINK_SWITCHES];
  int midi_loop;  // 0 untried, 1 waiting, 2 passed, 3 failed
  int64_t midi_sent;
  const char* usb;
  int pins;  // the LINK header's levels (-1: unread)
  int led_mode;
  char last_midi[24];
} test_t;

static bool knob_done(const test_t* t, int k) {
  return t->left[k] && t->right[k] && t->pressed[k];
}

static bool sw_done(const test_t* t, int id) {
  return id < LINK_KNOBS ? knob_done(t, id) : t->pressed[id];
}

static int done_count(const test_t* t) {
  int n = 0;
  for (int i = 0; i < LINK_SWITCHES; i++) {
    n += sw_done(t, i);
  }
  return n;
}

// the boxes to tap
enum { B_DONE,
       B_CAL,
       B_FLASH,
       B_LOOP,
       B_SPEAKER,
       B_OUT_L,
       B_OUT_R,
       B_LEDS,
       B_COUNT };
static int box[B_COUNT][4];

static void layout(void) {
  int W = lcd_width();
  int b[B_COUNT][4] = {
      {W - X(44), 1, X(42), Y(13)},    // DONE
      {X(118), Y(27), X(38), Y(10)},   // CAL
      {X(118), Y(47), X(38), Y(10)},   // FLASH
      {X(118), Y(87), X(38), Y(10)},   // LOOP
      {X(2), Y(122), X(76), Y(16)},    // SPEAKER
      {X(81), Y(122), X(76), Y(16)},   // OUT L
      {X(160), Y(122), X(76), Y(16)},  // OUT R
      {X(239), Y(122), X(78), Y(16)},  // LEDS
  };
  memcpy(box, b, sizeof box);
}

static void btn(int i, const char* label, bool on) {
  ui_button(box[i][0], box[i][1], box[i][2], box[i][3], label, on);
}

static color_t state_color(const test_t* t, int id) {
  if (t->down[id]) {
    return WHITE;
  }
  if (sw_done(t, id)) {
    return GREEN;
  }
  if (id < LINK_KNOBS && (t->left[id] || t->right[id] || t->pressed[id])) {
    return YELLOW;
  }
  return DARK;
}

static void cell(int x, int y, int w, int h, const char* label, color_t c) {
  gfx_fill_rect(x, y, w - 1, h - 1, c);
  gfx_text(x + (w - 1 - gfx_text_width(label, 1)) / 2, y + (h - 8) / 2, label, 1, c == DARK ? GRAY : BLACK);
}

static void draw(setup_env_t* e, const test_t* t) {
  int W = lcd_width();
  gfx_clear(BLACK);
  gfx_text(2, 3, "SETUP & TEST", 1, CYAN);
  btn(B_DONE, "DONE", true);

  // the status, left
  static const char* LEDS[] = {"LEDS: TEST", "LEDS: WHITE", "LEDS: RED", "LEDS: GREEN", "LEDS: BLUE"};
  int y = Y(18);
  const int dy = Y(10);
  gfx_printf(X(2), y, 1, WHITE, "Screen  %s", e->lcd);
  y += dy;
  gfx_printf(X(2), y, 1, touch_calibrated() ? WHITE : YELLOW, "Touch   %s", !e->touch ? "--" : touch_calibrated() ? "calibrated"
                                                                                                                  : "not calibrated");
  y += dy;
  gfx_printf(X(2), y, 1, e->host ? WHITE : YELLOW, "Codec   %s", e->host ? "ES8388 ok" : "no host board");
  y += dy;
  gfx_printf(X(2), y, 1, *e->ch32 ? WHITE : RED, "CH32    %s", *e->ch32 ? "" : "--");
  if (*e->ch32) {
    gfx_printf(X(2) + 8 * 6, y, 1, WHITE, "v%d", *e->ch32_version);
  }
  y += dy;
  if (e->sd) {
    gfx_printf(X(2), y, 1, WHITE, "SD      %luMB", (unsigned long)e->sd_mb);
  } else {
    gfx_text(X(2), y, "SD      --", 1, GRAY);
  }
  y += dy;
  gfx_printf(X(2), y, 1, WHITE, "Battery %.2fV", battery_volts());
  y += dy;
  gfx_printf(X(2), y, 1, WHITE, "USB     %s", t->usb);
  y += dy;
  static const char* LOOP[] = {"--", "waiting", "ok", "no answer"};
  gfx_printf(X(2), y, 1, t->midi_loop == 2 ? GREEN : t->midi_loop == 3 ? RED
                                                                       : WHITE,
             "MIDI    %s", LOOP[t->midi_loop]);
  y += dy;
  gfx_text(X(2), y, "LINK", 1, WHITE);
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    int on = t->pins >= 0 && (t->pins >> p & 1);
    gfx_fill_rect(X(50) + p * X(13), y, X(11), 8, t->pins < 0 ? DARK : on ? GREEN
                                                                          : RED);
  }
  y += dy;
  gfx_text(X(2), y, t->last_midi, 1, GRAY);
  btn(B_CAL, "CAL", false);
  btn(B_FLASH, "FLASH", false);
  btn(B_LOOP, "LOOP", t->midi_loop == 1);

  // every control, right: green once checked (a knob: turned both ways and pushed)
  int x0 = X(162);
  gfx_printf(x0, Y(18), 1, done_count(t) == LINK_SWITCHES ? GREEN : WHITE, "CONTROLS %d/%d", done_count(t), LINK_SWITCHES);
  for (int k = 0; k < LINK_KNOBS; k++) {
    char l[2] = {(char)('1' + k), 0};
    int x = x0 + k * X(19), w = X(19);
    cell(x, Y(30), w, Y(12), l, state_color(t, k));
    gfx_fill_rect(x + 1, Y(43), w / 3 - 1, Y(3), t->left[k] ? GREEN : DARK);
    gfx_fill_rect(x + w / 3, Y(43), w / 3 - 1, Y(3), t->pressed[k] ? GREEN : DARK);
    gfx_fill_rect(x + 2 * w / 3, Y(43), w / 3 - 2, Y(3), t->right[k] ? GREEN : DARK);
  }
  for (int b = 0; b < 14; b++) {
    char l[2] = {(char)('A' + b), 0};
    cell(x0 + (b % 7) * X(22), Y(50) + (b / 7) * Y(13), X(22), Y(13), l, state_color(t, LINK_SW_BUTTON(b)));
  }
  for (int n = 0; n < 27; n++) {
    cell(x0 + (n % 14) * X(11), Y(80) + (n / 14) * Y(13), X(11), Y(13), "", state_color(t, LINK_SW_KEY(n)));
  }
  gfx_text(x0, Y(108), "turn, push, press each", 1, GRAY);

  // audio and LEDs, below
  btn(B_SPEAKER, "SPEAKER", *e->tone & TONE_SPEAKER);
  btn(B_OUT_L, "OUT L", *e->tone & TONE_OUT_L);
  btn(B_OUT_R, "OUT R", *e->tone & TONE_OUT_R);
  btn(B_LEDS, LEDS[t->led_mode], t->led_mode != 0);
  ui_meter(X(2), Y(144), W - X(4), "IN L", e->peak_in[0]);
  ui_meter(X(2), Y(154), W - X(4), "IN R", e->peak_in[1]);
  ui_meter(X(2), Y(164), W - X(4), "MIC", *e->peak_mic);
  gfx_text(X(2), Y(180), "Tones: 440Hz. Line in: play something into AUDIO IN.", 1, GRAY);
  gfx_text(X(2), Y(190), "MIDI LOOP: a cable from MIDI OUT to MIDI IN first.", 1, GRAY);
  gfx_text(X(2), Y(200), "LINK: the header's pins, pulled up (green: high).", 1, GRAY);
  ui_present();
}

// each LED by its control's state (the test), or all one color
static void leds(const test_t* t, uint8_t out[LINK_LEDS_N][3]) {
  static const uint8_t SOLID[5][3] = {{0, 0, 0}, {120, 120, 120}, {160, 0, 0}, {0, 160, 0}, {0, 0, 160}};
  for (int i = 0; i < LINK_LEDS_N; i++) {
    if (t->led_mode) {
      memcpy(out[i], SOLID[t->led_mode], 3);
    } else if (t->down[i]) {
      memcpy(out[i], (uint8_t[]){120, 120, 120}, 3);
    } else if (sw_done(t, i)) {
      memcpy(out[i], (uint8_t[]){0, 60, 0}, 3);
    } else if (i < LINK_KNOBS && (t->left[i] || t->right[i] || t->pressed[i])) {
      memcpy(out[i], (uint8_t[]){60, 40, 0}, 3);
    } else {
      memcpy(out[i], (uint8_t[]){60, 0, 0}, 3);
    }
  }
}

void setup_run(setup_env_t* e) {
  setup_screen = "setup";
  static test_t t;
  memset(&t, 0, sizeof t);
  t.usb = "nothing";
  t.pins = -1;
  layout();
  if (*e->ch32) {
    for (int p = 0; p < LINK_SPARE_PINS; p++) {
      link_pin_mode(p, LINK_MODE_INPUT_PULLUP);
    }
  }
  uint8_t sent[LINK_LEDS_N][3] = {{1}};
  midi_parser_t din = {0};
  bool held = false;
  int64_t next_draw = 0, next_pins = 0;
  for (;;) {
    int64_t now = esp_timer_get_time();
    {
      link_event_t ev[48];
      int n = link_poll(ev, 48);  // (the board's, or devtools')
      for (int i = 0; i < n; i++) {
        midi_msg_t m;
        switch (ev[i].kind) {
          case LINK_DOWN:
            t.pressed[ev[i].id] = t.down[ev[i].id] = true;
            break;
          case LINK_UP:
            t.down[ev[i].id] = false;
            break;
          case LINK_TURN:
            if (ev[i].turn > 0) {
              t.right[ev[i].id] = true;
            } else {
              t.left[ev[i].id] = true;
            }
            break;
          case LINK_MIDI_IN:
            if (midi_parse(&din, ev[i].b, &m) && m.status != MIDI_CLOCK && m.status != 0xFE) {
              snprintf(t.last_midi, sizeof t.last_midi, "in: %02X %d %d", m.status, m.d1, m.d2);
              if (t.midi_loop == 1 && m.status == 0x9F && m.d1 == 60) {
                t.midi_loop = 2;
              }
            }
            break;
          case LINK_USB:
            t.usb = ev[i].id == LINK_USB_MIDI ? "MIDI device" : ev[i].id ? "not MIDI"
                                                                         : "nothing";
            break;
          default:
            break;
        }
      }
    }
    if (*e->ch32) {
      if (now >= next_pins) {
        t.pins = link_pin_read();
        next_pins = now + 100000;
      }
      uint8_t l[LINK_LEDS_N][3];
      leds(&t, l);
      if (memcmp(l, sent, sizeof l) && link_leds(0, l[0], LINK_LEDS_N)) {
        memcpy(sent, l, sizeof l);
      }
    }
    if (t.midi_loop == 1 && now - t.midi_sent > 300000) {
      t.midi_loop = 3;
    }

    // taps (one per touch)
    int x, y;
    bool touched = touch_read(&x, &y);
    if (touched && !held) {
      int hit = -1;
      for (int i = 0; i < B_COUNT; i++) {
        if (in(x, y, box[i][0], box[i][1], box[i][2], box[i][3])) {
          hit = i;
        }
      }
      switch (hit) {
        case B_DONE:
          *e->tone = 0;
          gpio_set_level(PIN_AMP_EN, e->host);  // (the speaker as it was: off with a host board)
          set_done();
          setup_screen = NULL;
          return;
        case B_CAL:
          ui_calibrate();
          break;
        case B_FLASH:
          if (e->host) {
            setup_flash(e);
          }
          break;
        case B_LOOP:
          if (*e->ch32) {
            const uint8_t on[3] = {0x9F, 60, 100}, off[3] = {0x8F, 60, 0};  // (channel 16, middle C)
            t.midi_loop = 1;
            t.midi_sent = now;
            link_midi_out(on, 3);
            link_midi_out(off, 3);
          }
          break;
        case B_SPEAKER:
          *e->tone ^= TONE_SPEAKER;
          gpio_set_level(PIN_AMP_EN, *e->tone & TONE_SPEAKER ? 0 : e->host);  // (low: on)
          break;
        case B_OUT_L:
          *e->tone ^= TONE_OUT_L;
          break;
        case B_OUT_R:
          *e->tone ^= TONE_OUT_R;
          break;
        case B_LEDS:
          t.led_mode = (t.led_mode + 1) % 5;
          break;
      }
    }
    held = touched;

    if (now >= next_draw) {
      draw(e, &t);
      for (int c = 0; c < 2; c++) {
        e->peak_in[c] *= 0.7f;
      }
      *e->peak_mic *= 0.7f;
      next_draw = now + 50000;
    }
    vTaskDelay(pdMS_TO_TICKS(4));
  }
}
