// The reference firmware's demo: every part of the board in use, and a check of it all. It flashes the host board's
// CH32V203 if it needs to, then shows every knob, button and key (lit while used, its LED too), plays a small synth
// from the keys, the screen and MIDI (out of the host board's jack, or the speaker without one), shows the inputs'
// levels, and sends the keys out as MIDI and clock pulses out of sync.
//
// Knobs: 1 cutoff, 2 resonance, 3 attack, 4 decay, 5 sustain, 6 release, 7 volume, 8 tempo (sync out); push one to
// reset it. Buttons: A/B octave down/up, C the next wave, D monitor the line in, E sync out on/off, F all notes off.
// The LINK header (the CH32V203's spare pins): PB8 is a CV out (PWM) following the cutoff; the others are inputs,
// their changes shown with the MIDI messages. (They can be I2C, SPI, a UART and ADC inputs too: see link.h.)
// Setup (setup.c): the CH32V203 is flashed (with its progress on screen) when it's blank or older, and the test
// screen runs the first time, and from SETUP. Hold BOOT while it starts to calibrate the touch panel again.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "battery.h"
#include "blemidi.h"
#include "board.h"
#include "boardcfg.h"
#include "devtools.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "es8311.h"
#include "es8388.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lcd.h"
#include "link.h"
#include "midi.h"
#include "nvs_flash.h"
#include "rgb.h"
#include "sdcard.h"
#include "setup.h"
#include "synth.h"
#include "touch.h"
#include "ui.h"

static const char* TAG = "demo";

static synth_t synth;
static QueueHandle_t notes;  // note events for the audio task: (note | on << 7)
static ui_state_t ui;
static volatile bool host, monitor;
static volatile float peak_in[2], peak_mic;
static volatile int tone;                 // setup's test tones (TONE_*)
static volatile uint32_t blocks[2];       // audio blocks each codec's task has done (devtools' audio)
static volatile int raw_mic, raw_out[2];  // the mic's last block's peak, and each codec's output's
static setup_env_t env;
static i2c_master_bus_handle_t bus;  // (the touch panel, the codecs)
static volatile bool open_setup, open_cal;
static volatile int frame_us, loop_us;  // the last frame's draw and send, the longest pass of the loop lately  // (devtools' setup)
static int octave, wave = WAVE_SAW;
static uint8_t leds[LINK_LEDS_N][3];
static bool leds_changed = true;
static int key_note[LINK_SWITCHES];  // the note each key started (to stop the same one)

// ---------------------------------------------------------------------------------------------- audio ---

static float peak(const int16_t* in, int ch, int frames) {
  int p = 0;
  for (int i = 0; i < frames; i++) {
    int v = abs(in[2 * i + ch]);
    p = v > p ? v : p;
  }
  return p / 32768.0f;
}

// both codecs call this, each from its own task: the synth plays on the host board's codec if there is one (else
// the speaker); the other one's input is only measured
static void audio_cb(audio_dev_t dev, const int16_t* in, int16_t* out, int frames, void* user) {
  blocks[dev]++;
  bool main_out = host ? dev == AUDIO_HOST : dev == AUDIO_ONBOARD;
  memset(out, 0, frames * 4);
  if (dev == AUDIO_HOST) {
    for (int c = 0; c < 2; c++) {
      float p = peak(in, c, frames);
      peak_in[c] = p > peak_in[c] ? p : peak_in[c];
    }
    if (monitor) {
      memcpy(out, in, frames * 4);
    }
  } else {
    float p = peak(in, 0, frames);
    peak_mic = p > peak_mic ? p : peak_mic;
    raw_mic = (int)(p * 32768);
  }
  if (main_out) {
    uint8_t e;
    while (xQueueReceive(notes, &e, 0)) {
      if (e & 0x80) {
        synth_note_on(&synth, e & 0x7F, 100);
      } else {
        synth_note_off(&synth, e & 0x7F);
      }
    }
    synth_render(&synth, out, frames);
  }
  // setup's test tones: 440Hz, on the speaker, or the host board's left or right
  static float phase[2];
  int t = tone, mask = dev == AUDIO_ONBOARD ? (t & TONE_SPEAKER ? 3 : 0) : (t & TONE_OUT_L ? 1 : 0) | (t & TONE_OUT_R ? 2 : 0);
  if (mask) {
    for (int i = 0; i < frames; i++) {
      int16_t v = (int16_t)(sinf(phase[dev] * 6.2831853f) * 8000);
      phase[dev] += 440.0f / AUDIO_RATE;
      phase[dev] -= phase[dev] >= 1;
      for (int c = 0; c < 2; c++) {
        if (mask >> c & 1) {
          out[2 * i + c] = v;
        }
      }
    }
  }
  raw_out[dev] = (int)(peak(out, 0, frames) * 32768);
}

static void note(int n, bool on) {
  if (n < 0 || n > 127) {
    return;
  }
  uint8_t e = (uint8_t)(n | on << 7);
  xQueueSend(notes, &e, 0);
}

// ----------------------------------------------------------------------------------------------- MIDI ---

static void midi_log(const char* src, const midi_msg_t* m) {
  if (m->status == MIDI_CLOCK || m->status == 0xFE) {
    return;  // (clock and active sensing: too many to show)
  }
  memmove(ui.midi[1], ui.midi[0], sizeof ui.midi[0] * 3);
  snprintf(ui.midi[0], sizeof ui.midi[0], "%s %02X %d %d", src, m->status, m->d1, m->d2);
}

static void midi_send(uint8_t status, int d1, int d2) {
  midi_msg_t m = {status, (uint8_t)d1, (uint8_t)d2};
  uint8_t b[3];
  int n = midi_encode(&m, b);
  link_midi_out(b, n);
  link_usb_midi_out(b, n);
  blemidi_send(b, n);
}

// the key LED for a note, if one's on the board (with this octave)
static int note_key(int n) {
  int k = n - 53 - octave * 12;
  return k >= 0 && k < 27 ? LINK_SW_KEY(k) : -1;
}

static void midi_in(const midi_msg_t* m) {
  int type = m->status & 0xF0;
  if (type == MIDI_NOTE_ON || type == MIDI_NOTE_OFF) {
    note(m->d1, type == MIDI_NOTE_ON);
    int k = note_key(m->d1);
    if (k >= 0) {
      memcpy(leds[k], type == MIDI_NOTE_ON ? (uint8_t[]){0, 80, 255} : (uint8_t[]){0, 0, 12}, 3);
      leds_changed = true;
    }
  }
}

// Bluetooth's MIDI. The notes it holds are let go if it goes away (out of range, say) before their note offs
static midi_parser_t ble;
static bool ble_was, ble_held[128];

static void ble_release(void) {
  for (int i = 0; i < 128; i++) {
    if (ble_held[i]) {
      midi_in(&(midi_msg_t){MIDI_NOTE_OFF, (uint8_t)i, 0});
      ble_held[i] = false;
    }
  }
  ble = (midi_parser_t){0};
}

// what came in while setup was up: dropped (some of it may have been already, its buffer full)
static void ble_flush(void) {
  uint8_t b[64];
  while (blemidi_read(b, sizeof b) > 0) {
  }
  ble_release();
}

static void ble_poll(void) {
  bool up = blemidi_connected();  // (before reading: all it sent is in by the time it's gone)
  uint8_t b[64];
  for (int n; (n = blemidi_read(b, sizeof b)) > 0;) {
    for (int i = 0; i < n; i++) {
      midi_msg_t m;
      if (midi_parse(&ble, b[i], &m)) {
        int type = m.status & 0xF0;
        if (type == MIDI_NOTE_ON || type == MIDI_NOTE_OFF) {
          ble_held[m.d1] = type == MIDI_NOTE_ON;
        }
        midi_in(&m);
        midi_log("BLE", &m);
      }
    }
  }
  if (up != ble_was) {
    ble_was = up;
    if (!up) {
      ble_release();
    }
    memmove(ui.midi[1], ui.midi[0], sizeof ui.midi[0] * 3);
    snprintf(ui.midi[0], sizeof ui.midi[0], "BLE: %s", up ? "connected" : "gone");
  }
}

// ----------------------------------------------------------------------------------------- the controls ---

static const char* KNOB_NAMES[LINK_KNOBS] = {"CUT", "RES", "ATK", "DEC", "SUS", "REL", "VOL", "BPM"};
static const uint8_t KNOB_DEFAULT[LINK_KNOBS] = {90, 40, 10, 50, 76, 50, 90, 50};

static float bpm(void) {
  return 60 + ui.knob[7] * 120 / 127.0f;
}

// the synth's patch from the knobs, and their text
static void apply_knobs(void) {
  synth_patch_t* p = &synth.patch;
  float k[LINK_KNOBS];
  for (int i = 0; i < LINK_KNOBS; i++) {
    k[i] = ui.knob[i] / 127.0f;
  }
  p->wave = wave;
  p->cutoff = 50 * powf(300, k[0]);  // 50Hz-15kHz
  p->resonance = k[1] * 0.95f;
  p->attack = 0.002f + k[2] * k[2] * 3;
  p->decay = 0.01f + k[3] * k[3] * 3;
  p->sustain = k[4];
  p->release = 0.01f + k[5] * k[5] * 4;
  p->volume = 1;
  int vol = ui.knob[6] * 33 / 127;
  if (host) {
    es8388_volume(vol);
  }
  es8311_volume(ui.knob[6] * 100 / 127);
  snprintf(ui.knob_text[0], 8, "%dHz", (int)p->cutoff);
  if (ui.ch32) {
    link_pin_write(LINK_PIN_PB8, ui.knob[0] * 255 / 127);  // (the CV out on the LINK header)
  }
  snprintf(ui.knob_text[1], 8, "R%d", ui.knob[1] * 100 / 127);
  snprintf(ui.knob_text[2], 8, "A%.2f", p->attack);
  snprintf(ui.knob_text[3], 8, "D%.2f", p->decay);
  snprintf(ui.knob_text[4], 8, "S%d%%", (int)(p->sustain * 100));
  snprintf(ui.knob_text[5], 8, "R%.2f", p->release);
  snprintf(ui.knob_text[6], 8, "V%d", vol);
  snprintf(ui.knob_text[7], 8, "%d", (int)bpm());
  // a knob's LED: its value as a color, blue to red
  for (int i = 0; i < LINK_KNOBS; i++) {
    leds[LINK_SW_KNOB(i)][0] = (uint8_t)(k[i] * 200);
    leds[LINK_SW_KNOB(i)][1] = 10;
    leds[LINK_SW_KNOB(i)][2] = (uint8_t)((1 - k[i]) * 200);
  }
  leds_changed = true;
}

static void sync_set(bool on) {
  ui.sync = on;
  if (on) {
    link_sync_clock(bpm(), 2, 15);  // (volcas and Pocket Operators: 2 pulses a quarter note)
  } else {
    link_sync_stop();
  }
}

static void set_down(int id, bool d) {
  if (d) {
    ui.down[id / 8] |= 1 << (id % 8);
  } else {
    ui.down[id / 8] &= ~(1 << (id % 8));
  }
}

static void key(int id, bool down) {
  int n = id - LINK_SW_FIRST_KEY;
  if (down) {
    key_note[id] = 53 + octave * 12 + n;  // (the lowest key is F3)
  }
  note(key_note[id], down);
  midi_send(down ? MIDI_NOTE_ON : MIDI_NOTE_OFF, key_note[id], down ? 100 : 0);
  memcpy(leds[id], down ? (uint8_t[]){255, 120, 0} : (uint8_t[]){0, 0, 12}, 3);
  leds_changed = true;
}

static void control(int id, bool down) {
  set_down(id, down);
  if (id >= LINK_SW_FIRST_KEY) {
    key(id, down);
    return;
  }
  if (id >= LINK_SW_BUTTON(0)) {
    memcpy(leds[id], down ? (uint8_t[]){255, 255, 255} : (uint8_t[]){8, 8, 8}, 3);
    leds_changed = true;
  }
  if (!down) {
    return;
  }
  if (id < LINK_KNOBS) {  // a knob's push: back to its default
    ui.knob[id] = KNOB_DEFAULT[id];
    apply_knobs();
    return;
  }
  switch (id - LINK_SW_BUTTON(0)) {
    case 0:
      octave = octave > -3 ? octave - 1 : octave;
      break;
    case 1:
      octave = octave < 3 ? octave + 1 : octave;
      break;
    case 2:
      wave = ui.wave = (wave + 1) % WAVE_COUNT;
      apply_knobs();
      break;
    case 3:
      monitor = ui.monitor = !ui.monitor;
      break;
    case 4:
      sync_set(!ui.sync);
      break;
    case 5:
      synth_all_off(&synth);
      break;
  }
}

static void turn(int k, int detents) {
  int v = ui.knob[k] + detents * 2;
  ui.knob[k] = v < 0 ? 0 : v > 127 ? 127
                                   : v;
  apply_knobs();
  if (k == 7 && ui.sync) {
    sync_set(true);
  }
}

// the demo's LEDs, and the LINK header's pins
static void start_board(void) {
  for (int i = 0; i < LINK_LEDS_N; i++) {
    memcpy(leds[i], i < LINK_KNOBS ? (uint8_t[]){0, 0, 0} : i < LINK_SW_FIRST_KEY ? (uint8_t[]){8, 8, 8}
                                                                                  : (uint8_t[]){0, 0, 12},
           3);
  }
  // the LINK header's spare pins: PB8 a CV out (PWM: through an RC filter) following the cutoff, the rest inputs pulled up
  if (ui.ch32) {
    for (int p = 0; p < LINK_SPARE_PINS; p++) {
      link_pin_mode(p, p == LINK_PIN_PB8 ? LINK_MODE_PWM : LINK_MODE_INPUT_PULLUP);
    }
  }
  leds_changed = true;
}

// ----------------------------------------------------------------------------------------- drawing ---
// The screen's drawn on a task of its own (20 frames a second), so the main loop never waits on it: a frame takes
// 20-30ms to draw and send, and touches and the board are read every few ms meanwhile. Anything else that draws
// (setup, calibration) takes draw_lock first.

static SemaphoreHandle_t draw_lock;

static void draw_task(void* arg) {
  TickType_t last = xTaskGetTickCount();
  for (;;) {
    xSemaphoreTake(draw_lock, portMAX_DELAY);
    ui.level_in[0] = peak_in[0];  // levels: shown, then let fall
    ui.level_in[1] = peak_in[1];
    ui.level_mic = peak_mic;
    peak_in[0] *= 0.7f;
    peak_in[1] *= 0.7f;
    peak_mic *= 0.7f;
    ui.voices = synth_active(&synth);
    rgb_set(0, (uint8_t)(ui.voices * 6), 20);
    int64_t t0 = esp_timer_get_time();
    ui_draw(&ui);
    frame_us = (int)(esp_timer_get_time() - t0);
    xSemaphoreGive(draw_lock);
    vTaskDelayUntil(&last, pdMS_TO_TICKS(50));
  }
}

// ------------------------------------------------------------------------------------------ the screen ---

static int touched[TOUCH_MAX], touched_id[TOUCH_MAX], n_touched;  // what each finger was on (ui_hit), and its id

static bool is_key(int hit) {
  return hit >= LINK_SW_FIRST_KEY && hit < LINK_SWITCHES;
}

static bool has(const int* a, int n, int v) {
  for (int i = 0; i < n; i++) {
    if (a[i] == v) {
      return true;
    }
  }
  return false;
}

// a finger's come onto something (ui_hit)
static void touch_on(int hit) {
  if (is_key(hit)) {
    control(hit, true);
  } else if (hit >= 100 && hit < 100 + WAVE_COUNT) {
    wave = ui.wave = hit - 100;
    apply_knobs();
  } else if (hit == 200) {
    monitor = ui.monitor = !ui.monitor;
  } else if (hit == 201) {
    sync_set(!ui.sync);
  } else if (hit == 300) {
    open_setup = false;
    for (int j = 0; j < n_touched; j++) {  // (keys up first)
      if (is_key(touched[j])) {
        control(touched[j], false);
      }
    }
    n_touched = 0;
    xSemaphoreTake(draw_lock, portMAX_DELAY);
    setup_run(&env);
    touch_wait_up();  // (DONE's finger: on SETUP's spot)
    xSemaphoreGive(draw_lock);
    ble_flush();
    start_board();  // (setup changed the LEDs and the LINK header: back as the demo has them)
  }
}

// ---------------------------------------------------------------------------------------- devtools ---
// Commands on the USB-C console (devtools.h, fw/tools/devtool.py): to look at it all, and to work it without hands.

static const char* cmd_status(int argc, char** argv) {
  devtools_printf("screen %s", setup_screen ? setup_screen : "demo");
  devtools_printf("lcd %s %dx%d, touch %s", ui.lcd, lcd_width(), lcd_height(), touch_calibrated() ? "calibrated" : "not calibrated");
  devtools_printf("host %s, ch32 %s v%d, sd %s %luMB, battery %.2fV", host ? "yes" : "no", ui.ch32 ? "ok" : "no",
                  ui.ch32_version, ui.sd ? "ok" : "no", (unsigned long)ui.sd_mb, battery_volts());
  char k[96];
  int n = 0;
  for (int i = 0; i < LINK_KNOBS; i++) {
    n += snprintf(k + n, sizeof k - n, "%s%s %d", i ? ", " : "", KNOB_NAMES[i], ui.knob[i]);
  }
  devtools_printf("knobs %s", k);
  devtools_printf("ble %s", blemidi_connected() ? "connected" : "no");
  devtools_printf("wave %d, octave %d, voices %d, monitor %d, sync %d", wave, octave, ui.voices, monitor, ui.sync);
  devtools_printf("frame %dms (sent in %dms), slowest loop %dms", frame_us / 1000, ui_send_us() / 1000, loop_us / 1000);
  loop_us = 0;
  devtools_printf("levels in %.2f %.2f, mic %.2f", ui.level_in[0], ui.level_in[1], ui.level_mic);
  for (int i = 0; i < 4; i++) {
    if (ui.midi[i][0]) {
      devtools_printf("log %s", ui.midi[i]);
    }
  }
  return NULL;
}

static const char* cmd_audio(int argc, char** argv) {
  devtools_printf("blocks onboard %lu, host %lu; mic peak %d; out peak %d %d; amp %s", (unsigned long)blocks[AUDIO_ONBOARD],
                  (unsigned long)blocks[AUDIO_HOST], raw_mic, raw_out[0], raw_out[1], gpio_get_level(PIN_AMP_EN) ? "off" : "on");
  char s[200];
  int n = 0;
  static const uint8_t R[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D,
                              0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x1B, 0x1C, 0x31, 0x32,
                              0x37, 0x45, 0xFD, 0xFE, 0xFF};
  for (int i = 0; i < sizeof R; i++) {
    n += snprintf(s + n, sizeof s - n, "%02x:%02x ", R[i], es8311_reg(R[i]) & 0xFF);
  }
  devtools_printf("es8311 %s", s);
  return NULL;
}

// a register on the I2C bus: read, or written then read
static const char* cmd_i2c(int argc, char** argv) {
  if (argc < 3) {
    return "i2c <addr> <reg> [value] (hex)";
  }
  i2c_device_config_t d = {.dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = strtol(argv[1], NULL, 16), .scl_speed_hz = 100000};
  i2c_master_dev_handle_t h;
  if (i2c_master_bus_add_device(bus, &d, &h) != ESP_OK) {
    return "can't add it";
  }
  uint8_t b[2] = {(uint8_t)strtol(argv[2], NULL, 16), argc > 3 ? (uint8_t)strtol(argv[3], NULL, 16) : 0}, v;
  esp_err_t e = argc > 3 ? i2c_master_transmit(h, b, 2, 50) : ESP_OK;
  if (e == ESP_OK) {
    e = i2c_master_transmit_receive(h, b, 1, &v, 1, 50);
  }
  i2c_master_bus_rm_device(h);
  if (e != ESP_OK) {
    return "no answer";
  }
  devtools_printf("%02x", v);
  return NULL;
}

static const char* cmd_tap(int argc, char** argv) {
  if (argc < 3) {
    return "tap x y [ms]";
  }
  touch_inject(0, atoi(argv[1]), atoi(argv[2]), argc > 3 ? atoi(argv[3]) : 150);
  return NULL;
}

static const char* cmd_touch2(int argc, char** argv) {
  if (argc < 5) {
    return "touch2 x1 y1 x2 y2 [ms]";
  }
  int ms = argc > 5 ? atoi(argv[5]) : 150;
  touch_inject(0, atoi(argv[1]), atoi(argv[2]), ms);
  touch_inject(1, atoi(argv[3]), atoi(argv[4]), ms);
  return NULL;
}

// the board's shared settings (boardcfg.h, fw/BOARD-DATA.md): every one (passwords left out)
static const char* cmd_board(int argc, char** argv) {
  nvs_iterator_t it = NULL;
  esp_err_t e = nvs_entry_find(BOARDCFG_PARTITION, NULL, NVS_TYPE_ANY, &it);
  if (e == ESP_ERR_NVS_NOT_FOUND) {
    devtools_printf("(nothing yet)");
    return NULL;
  }
  if (e != ESP_OK) {
    return "no board partition";
  }
  while (e == ESP_OK) {
    nvs_entry_info_t i;
    nvs_entry_info(it, &i);
    char v[72] = "";
    if (i.type == NVS_TYPE_STR) {
      if (!strcmp(i.key, "pass")) {
        strcpy(v, "(set)");
      } else {
        boardcfg_get_str(i.namespace_name, i.key, v, sizeof v);
      }
    }
    devtools_printf("%s/%s %s", i.namespace_name, i.key, v);
    e = nvs_entry_next(&it);
  }
  nvs_release_iterator(it);
  return NULL;
}

static const char* cmd_wifi(int argc, char** argv) {
  if (argc == 3 || (argc == 2 && !strcmp(argv[1], "-"))) {
    bool forget = argc == 2;
    if (!boardcfg_set_str("wifi", "ssid", forget ? NULL : argv[1]) || !boardcfg_set_str("wifi", "pass", forget ? NULL : argv[2])) {
      return forget ? NULL : "couldn't keep it";
    }
    return NULL;
  }
  char ssid[33];
  devtools_printf("%s", boardcfg_get_str("wifi", "ssid", ssid, sizeof ssid) ? ssid : "(none)");
  return NULL;
}

static const char* cmd_name(int argc, char** argv) {
  if (argc > 1) {
    bool forget = !strcmp(argv[1], "-");
    return boardcfg_set_str("board", "name", forget ? NULL : argv[1]) || forget ? NULL : "couldn't keep it";
  }
  char n[33];
  devtools_printf("%s", boardcfg_get_str("board", "name", n, sizeof n) ? n : "(none)");
  return NULL;
}

static const char* cmd_touchcal(int argc, char** argv) {
  if (argc > 1 && !strcmp(argv[1], "run")) {
    open_cal = true;  // (on the main task: it draws)
    return NULL;
  }
  touch_cal_t c;
  touch_cal_get(&c);
  devtools_printf("%s: x = %.4f rx + %.4f ry + %.1f, y = %.4f rx + %.4f ry + %.1f", touch_calibrated() ? "saved" : "the guess",
                  c.a, c.b, c.c, c.d, c.e, c.f);
  return NULL;
}

static const char* cmd_fingers(int argc, char** argv) {
  touch_point_t f[TOUCH_MAX];
  int n = touch_fingers(f, TOUCH_MAX);
  devtools_printf("%d", n);
  for (int i = 0; i < n; i++) {
    devtools_printf("id %d at %d %d: %d", f[i].id, f[i].x, f[i].y, ui_hit(f[i].x, f[i].y));
  }
  return NULL;
}

// a switch by name: k1-k8 (a knob's push), A-N (a button), key0-key26 (a key, from the lowest), or its id
static int switch_id(const char* s) {
  int n;
  if ((s[0] == 'k' || s[0] == 'K') && s[1] >= '1' && s[1] <= '8' && !s[2]) {
    return LINK_SW_KNOB(s[1] - '1');
  }
  if (!s[1] && ((s[0] >= 'A' && s[0] <= 'N') || (s[0] >= 'a' && s[0] <= 'n'))) {
    return LINK_SW_BUTTON((s[0] | 0x20) - 'a');
  }
  if (!strncmp(s, "key", 3) && (n = atoi(s + 3)) >= 0 && n < 27 && s[3]) {
    return LINK_SW_KEY(n);
  }
  n = atoi(s);
  return (s[0] >= '0' && s[0] <= '9' && n < LINK_SWITCHES) ? n : -1;
}

static const char* cmd_press(int argc, char** argv) {
  int id = argc > 1 ? switch_id(argv[1]) : -1;
  if (id < 0) {
    return "press <k1-k8|A-N|key0-key26|id> [ms]";
  }
  link_inject(&(link_event_t){.kind = LINK_DOWN, .id = (uint8_t)id});
  vTaskDelay(pdMS_TO_TICKS(argc > 2 ? atoi(argv[2]) : 150));
  link_inject(&(link_event_t){.kind = LINK_UP, .id = (uint8_t)id});
  return NULL;
}

static const char* cmd_turn(int argc, char** argv) {
  int k = argc > 2 ? atoi(argv[1]) : 0, d = argc > 2 ? atoi(argv[2]) : 0;
  if (k < 1 || k > LINK_KNOBS || !d || d < -127 || d > 127) {
    return "turn <knob 1-8> <detents, - left>";
  }
  link_inject(&(link_event_t){.kind = LINK_TURN, .id = (uint8_t)(k - 1), .turn = (int8_t)d});
  return NULL;
}

static const char* cmd_midi(int argc, char** argv) {
  if (argc < 2) {
    return "midi <hex bytes> (e.g. 90 3c 64)";
  }
  for (int i = 1; i < argc; i++) {
    link_inject(&(link_event_t){.kind = LINK_MIDI_IN, .b = (uint8_t)strtol(argv[i], NULL, 16)});
  }
  return NULL;
}

static const char* cmd_link(int argc, char** argv) {
  if (argc < 2) {
    return "link <cmd> [data...] (hex)";
  }
  uint8_t d[LINK_MAX_DATA], a[LINK_MAX_DATA];
  int n = 0;
  for (int i = 2; i < argc && n < LINK_MAX_DATA; i++) {
    d[n++] = (uint8_t)strtol(argv[i], NULL, 16);
  }
  int len = link_ask((uint8_t)strtol(argv[1], NULL, 16), d, n, a);
  if (len < 0) {
    return "no answer";
  }
  char s[3 * LINK_MAX_DATA + 1] = "";
  for (int i = 0; i < len; i++) {
    sprintf(s + 3 * i, "%02x ", a[i]);
  }
  devtools_printf("%d: %s", len, s);
  return NULL;
}

static const char* cmd_setup(int argc, char** argv) {
  if (setup_screen) {
    return "it's up already";
  }
  open_setup = true;
  return NULL;
}

static const char* cmd_forget(int argc, char** argv) {
  setup_forget();
  return NULL;
}

static void devtools_init(void) {
  devtools_start();
  devtools_cmd("status", NULL, "what it is and what it's doing", cmd_status);
  devtools_cmd("audio", NULL, "the codecs: blocks done, the mic, the ES8311's registers", cmd_audio);
  devtools_cmd("i2c", "<addr> <reg> [value]", "an I2C register: read, or write then read (hex)", cmd_i2c);
  devtools_cmd("tap", "x y [ms]", "touch the screen there (150ms)", cmd_tap);
  devtools_cmd("touch2", "x1 y1 x2 y2 [ms]", "two fingers at once (150ms)", cmd_touch2);
  devtools_cmd("board", NULL, "the board's shared settings (fw/BOARD-DATA.md)", cmd_board);
  devtools_cmd("wifi", "[ssid pass | -]", "the Wi-Fi network every firmware can use (-: forget it)", cmd_wifi);
  devtools_cmd("name", "[name | -]", "this board's name (for Wi-Fi, Bluetooth, USB; -: none)", cmd_name);
  devtools_cmd("touchcal", "[run]", "the touch calibration in use; run: calibrate again (on screen)", cmd_touchcal);
  devtools_cmd("fingers", NULL, "the fingers on the screen now, and what each is on (ui_hit)", cmd_fingers);
  devtools_cmd("press", "<k1-k8|A-N|key0-key26|id> [ms]", "press a knob, button or key (150ms)", cmd_press);
  devtools_cmd("turn", "<knob 1-8> <detents>", "turn a knob (- to the left)", cmd_turn);
  devtools_cmd("midi", "<hex...>", "MIDI in, as if at the MIDI IN jack", cmd_midi);
  devtools_cmd("link", "<cmd> [data...]", "a LINK command to the CH32V203 (hex, hostproto.h): its answer", cmd_link);
  devtools_cmd("setup", NULL, "the setup & test screen", cmd_setup);
  devtools_cmd("forget", NULL, "setup comes up again at the next start", cmd_forget);
}

// ------------------------------------------------------------------------------------------------ start ---

void app_main(void) {
  devtools_init();
  if (nvs_flash_init() != ESP_OK) {  // (this firmware's own settings)
    nvs_flash_erase();
    nvs_flash_init();
  }
  boardcfg_init();  // (the board's: the touch calibration, Wi-Fi, its name; shared by every firmware)
  gpio_config_t g = {.pin_bit_mask = 1ULL << PIN_BOOT, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
  gpio_config(&g);
  gpio_config_t amp = {.pin_bit_mask = 1ULL << PIN_AMP_EN, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&amp);
  gpio_set_level(PIN_AMP_EN, 1);  // (off until the codec's set up: no pop)

  i2c_master_bus_config_t bc = {
      .i2c_port = I2C_NUM_0, .sda_io_num = PIN_I2C_SDA, .scl_io_num = PIN_I2C_SCL, .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};  // (the board has its own: these only help)
  ESP_ERROR_CHECK(i2c_new_master_bus(&bc, &bus));

  // the screen and touch
  lcd_type_t lt = lcd_init(false);
  ui.lcd = lt == LCD_ST7796 ? "4in" : "2.8in";
  ui_init(lcd_width(), lcd_height());
  devtools_screen(ui_pixels(), lcd_width(), lcd_height());
  lcd_backlight(true);
  bool touch = touch_init(bus, lcd_width(), lcd_height(), false);
  if (touch && (!touch_calibrated() || !gpio_get_level(PIN_BOOT))) {
    ui_calibrate();
  }
  ui.touch_cal = touch_calibrated();

  rgb_init();
  rgb_set(0, 0, 20);
  battery_init();
  ui.sd = sdcard_mount();
  ui.sd_mb = sdcard_mb();

  // audio: the host board's codec (if it's there), and the screen board's
  synth_init(&synth, AUDIO_RATE);
  notes = xQueueCreate(64, 1);
  host = ui.host = es8388_init(bus);
  if (host) {
    audio_start(AUDIO_HOST, audio_cb, NULL);
  }
  audio_start(AUDIO_ONBOARD, audio_cb, NULL);
  if (es8311_init(bus) && !host) {
    gpio_set_level(PIN_AMP_EN, 0);  // the speaker on (with the host board, its jack is the output)
  }

  // setup: the CH32V203 flashed if it's blank or an older firmware (on screen), then the test screen the first time
  env = (setup_env_t){.lcd = ui.lcd, .touch = touch, .host = host, .sd = ui.sd, .sd_mb = ui.sd_mb, .ch32 = &ui.ch32, .ch32_version = &ui.ch32_version, .tone = &tone, .peak_in = peak_in, .peak_mic = &peak_mic};
  if (host) {
    ui.ch32 = link_start(false);
    ui.ch32_version = link_version();
    if ((!ui.ch32 || ui.ch32_version != LINK_FW_VERSION) && ch32_have_firmware()) {
      setup_flash(&env);
    }
  }
  if (!setup_done()) {
    setup_run(&env);
  }
  start_board();
  memcpy(ui.knob, KNOB_DEFAULT, sizeof ui.knob);
  memcpy(ui.knob_name, KNOB_NAMES, sizeof ui.knob_name);
  ui.wave = wave;
  apply_knobs();
  ESP_LOGI(TAG, "host %d, CH32 %d (v%d), SD %d (%luMB), touch %d", host, ui.ch32, ui.ch32_version, ui.sd,
           (unsigned long)ui.sd_mb, touch);

  char name[33];
  blemidi_start(boardcfg_get_str("board", "name", name, sizeof name) ? name : "esp32s3synth");

  midi_parser_t din = {0}, usb = {0};
  int64_t next_battery = 0;
  draw_lock = xSemaphoreCreateMutex();
  xTaskCreatePinnedToCore(draw_task, "draw", 4096, NULL, 2, NULL, 1);  // (core 1: the audio's there too, above it)
  for (;;) {
    int64_t now = esp_timer_get_time();

    // the board: turns, presses, MIDI
    {
      link_event_t ev[48];
      int n = link_poll(ev, 48);  // (the board's, or devtools')
      for (int i = 0; i < n; i++) {
        midi_msg_t m;
        switch (ev[i].kind) {
          case LINK_DOWN:
            control(ev[i].id, true);
            break;
          case LINK_UP:
            control(ev[i].id, false);
            break;
          case LINK_TURN:
            turn(ev[i].id, ev[i].turn);
            break;
          case LINK_MIDI_IN:
            if (midi_parse(&din, ev[i].b, &m)) {
              midi_in(&m);
              midi_log("DIN", &m);
            }
            break;
          case LINK_USB_MIDI_IN:
            if (midi_parse(&usb, ev[i].b, &m)) {
              midi_in(&m);
              midi_log("USB", &m);
            }
            break;
          case LINK_USB:
            snprintf(ui.midi[0], sizeof ui.midi[0], "USB: %s",
                     ev[i].id == LINK_USB_MIDI ? "MIDI device" : ev[i].id ? "not MIDI"
                                                                          : "unplugged");
            break;
          case LINK_PIN:
            memmove(ui.midi[1], ui.midi[0], sizeof ui.midi[0] * 3);
            snprintf(ui.midi[0], sizeof ui.midi[0], "LINK pin %d: %s", ev[i].id + 2, ev[i].b ? "high" : "low");
            break;
        }
      }
      ble_poll();
      if (leds_changed && ui.ch32) {
        leds_changed = !link_leds(0, leds[0], LINK_LEDS_N);
      }
    }

    // the screen: each finger (up to 2) holds a key, or taps a button, as it lands on it (sliding: key to key)
    touch_point_t f[TOUCH_MAX];
    int n = touch_fingers(f, TOUCH_MAX), hits[TOUCH_MAX], ids[TOUCH_MAX];
    for (int i = 0; i < n; i++) {
      ids[i] = f[i].id;
      hits[i] = ui_hit(f[i].x, f[i].y);
    }
    for (int j = 0; j < n_touched; j++) {  // keys no finger holds now
      if (is_key(touched[j]) && !has(hits, n, touched[j])) {
        control(touched[j], false);
      }
    }
    for (int i = 0; i < n; i++) {  // what each finger's come onto
      bool was = false;
      for (int j = 0; j < n_touched; j++) {
        was |= touched_id[j] == ids[i] && touched[j] == hits[i];
      }
      if (!was && !(is_key(hits[i]) && has(touched, n_touched, hits[i]))) {
        touch_on(hits[i]);
      }
    }
    memcpy(touched, hits, sizeof hits);
    memcpy(touched_id, ids, sizeof ids);
    n_touched = n;
    if (open_setup) {
      touch_on(300);
    }
    if (open_cal) {
      open_cal = false;
      xSemaphoreTake(draw_lock, portMAX_DELAY);
      ui_calibrate();
      touch_wait_up();
      xSemaphoreGive(draw_lock);
    }

    if (now >= next_battery) {
      ui.battery = battery_volts();
      next_battery = now + 2000000;
    }
    int pass = (int)(esp_timer_get_time() - now);
    loop_us = pass > loop_us ? pass : loop_us;
    vTaskDelay(pdMS_TO_TICKS(3));  // (the touch panel and the board read every 3ms or so: the drawing's elsewhere)
  }
}
