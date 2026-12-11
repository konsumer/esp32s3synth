#include "touch.h"

#include <math.h>
#include <string.h>

#include "board.h"
#include "boardcfg.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

static const char* TAG = "touch";
static i2c_master_dev_handle_t dev;
static touch_cal_t cal;
static bool saved;
static int W, H;

static bool flipped;

// a calibration for the screen turned 180 degrees (x to W-1-x, y to H-1-y), and back
static touch_cal_t turned(const touch_cal_t* c) {
  return (touch_cal_t){-c->a, -c->b, W - 1 - c->c, -c->d, -c->e, H - 1 - c->f};
}

// The saved calibration: the board's (boardcfg: shared by every firmware, for the screen not turned, w x h), else
// one this firmware kept in its own NVS before there was a shared place (moved there)
static void load(void) {
  touch_cal_t c;
  size_t len = sizeof c;
  uint16_t sw = W, sh = H;
  nvs_handle_t n;
  if (boardcfg_open("touch", NVS_READONLY, &n) == ESP_OK) {
    saved = nvs_get_blob(n, "cal", &c, &len) == ESP_OK && len == sizeof c;
    nvs_get_u16(n, "w", &sw);
    nvs_get_u16(n, "h", &sh);
    nvs_close(n);
  }
  if (!saved && nvs_open("touch", NVS_READWRITE, &n) == ESP_OK) {
    len = sizeof c;
    if (nvs_get_blob(n, "cal", &c, &len) == ESP_OK && len == sizeof c) {
      cal = c;
      touch_cal_set(&c, true);  // (moved: kept the shared way from now on)
      nvs_erase_key(n, "cal");
      nvs_commit(n);
      sw = W;
      sh = H;
      saved = true;
    }
    nvs_close(n);
  }
  if (!saved) {
    return;
  }
  if (sw != W || sh != H) {  // (saved for another size of screen: scaled)
    float kx = (float)W / sw, ky = (float)H / sh;
    c = (touch_cal_t){c.a * kx, c.b * kx, c.c * kx, c.d * ky, c.e * ky, c.f * ky};
  }
  cal = flipped ? turned(&c) : c;
}

bool touch_init(i2c_master_bus_handle_t bus, int w, int h, bool flip) {
  W = w;
  H = h;
  gpio_config_t g = {.pin_bit_mask = 1ULL << PIN_TOUCH_RST, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&g);
  gpio_set_level(PIN_TOUCH_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level(PIN_TOUCH_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(300));  // (it reads nothing until then)
  i2c_device_config_t d = {
      .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = I2C_ADDR_TOUCH, .scl_speed_hz = 400000};
  if (i2c_master_bus_add_device(bus, &d, &dev) != ESP_OK) {
    return false;
  }
  // the guess: the panel is portrait (its x across the short side); the display a quarter turn from it
  cal = flip ? (touch_cal_t){0, -1, w - 1, 1, 0, 0} : (touch_cal_t){0, 1, 0, -1, 0, h - 1};
  flipped = flip;
  load();
  uint8_t r = 0x02, st;
  for (int i = 0; i < 5; i++) {  // (it doesn't always answer: a few tries)
    if (i2c_master_transmit_receive(dev, &r, 1, &st, 1, 50) == ESP_OK) {
      ESP_LOGI(TAG, "FT6336, %s", saved ? "calibrated" : "not calibrated");
      return true;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

// TD_STATUS (how many fingers), then each finger's 6: XH (its event in the top 2 bits), XL, YH (its id in the top 4),
// YL, WEIGHT, MISC. In the panel's coordinates; lifted fingers left out.
static int read_raw(touch_point_t* out) {
  uint8_t r = 0x02, p[13];
  if (!dev || i2c_master_transmit_receive(dev, &r, 1, p, sizeof p, 20) != ESP_OK) {
    return 0;
  }
  int n = p[0] & 0x0F, got = 0;
  for (int i = 0; i < n && i < TOUCH_MAX; i++) {
    const uint8_t* f = p + 1 + 6 * i;
    if (f[0] >> 6 == 1) {
      continue;  // (event 1: lifted)
    }
    out[got++] = (touch_point_t){.x = (f[0] & 0x0F) << 8 | f[1], .y = (f[2] & 0x0F) << 8 | f[3], .id = f[2] >> 4};
  }
  return got;
}

bool touch_read_raw(int* rx, int* ry) {
  touch_point_t f[TOUCH_MAX];
  if (!read_raw(f)) {
    return false;
  }
  *rx = f[0].x;
  *ry = f[0].y;
  return true;
}

static touch_point_t injected[TOUCH_MAX];
static int64_t inj_until[TOUCH_MAX];

void touch_inject(int finger, int x, int y, int ms) {
  if (finger >= 0 && finger < TOUCH_MAX) {
    injected[finger] = (touch_point_t){.x = x, .y = y, .id = 8 + finger};
    inj_until[finger] = esp_timer_get_time() + ms * 1000LL;
  }
}

static int clamp(int v, int hi) {
  return v < 0 ? 0 : v >= hi ? hi - 1
                             : v;
}

int touch_fingers(touch_point_t* out, int max) {
  int got = 0;
  int64_t now = esp_timer_get_time();
  for (int i = 0; i < TOUCH_MAX && got < max; i++) {
    if (now < inj_until[i]) {
      out[got++] = injected[i];
    }
  }
  if (got) {
    return got;  // (injected: the panel's left out meanwhile)
  }
  touch_point_t f[TOUCH_MAX];
  int n = read_raw(f);
  for (int i = 0; i < n && got < max; i++) {
    out[got++] = (touch_point_t){.x = clamp((int)lroundf(cal.a * f[i].x + cal.b * f[i].y + cal.c), W),
                                 .y = clamp((int)lroundf(cal.d * f[i].x + cal.e * f[i].y + cal.f), H),
                                 .id = f[i].id};
  }
  return got;
}

void touch_wait_up(void) {
  touch_point_t f[TOUCH_MAX];
  while (touch_fingers(f, TOUCH_MAX)) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

bool touch_read(int* x, int* y) {
  touch_point_t f;
  if (!touch_fingers(&f, 1)) {
    return false;
  }
  *x = f.x;
  *y = f.y;
  return true;
}

bool touch_calibrated(void) {
  return saved;
}

// the least-squares fit of [rx ry 1] . (p, q, r) = s over n points: the normal equations (3x3), by Cramer's rule
static bool fit(const int* rx, const int* ry, const int* s, int n, float* p, float* q, float* r) {
  double xx = 0, xy = 0, x1 = 0, yy = 0, y1 = 0, xs = 0, ys = 0, s1 = 0;
  for (int i = 0; i < n; i++) {
    xx += (double)rx[i] * rx[i];
    xy += (double)rx[i] * ry[i];
    x1 += rx[i];
    yy += (double)ry[i] * ry[i];
    y1 += ry[i];
    xs += (double)rx[i] * s[i];
    ys += (double)ry[i] * s[i];
    s1 += s[i];
  }
  double m[3][3] = {{xx, xy, x1}, {xy, yy, y1}, {x1, y1, n}}, v[3] = {xs, ys, s1}, out[3];
#define DET(a) (a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) + \
                a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]))
  double det = DET(m);
  if (fabs(det) < 1e-6) {
    return false;  // (the points in a line)
  }
  for (int k = 0; k < 3; k++) {
    double t[3][3];
    memcpy(t, m, sizeof t);
    for (int i = 0; i < 3; i++) {
      t[i][k] = v[i];
    }
    out[k] = DET(t) / det;
  }
#undef DET
  *p = (float)out[0];
  *q = (float)out[1];
  *r = (float)out[2];
  return true;
}

bool touch_cal_fit(const int* sx, const int* sy, const int* rx, const int* ry, int n, touch_cal_t* c, float* worst) {
  if (n < 3 || !fit(rx, ry, sx, n, &c->a, &c->b, &c->c) || !fit(rx, ry, sy, n, &c->d, &c->e, &c->f)) {
    return false;
  }
  float w = 0;
  for (int i = 0; i < n; i++) {
    float dx = c->a * rx[i] + c->b * ry[i] + c->c - sx[i], dy = c->d * rx[i] + c->e * ry[i] + c->f - sy[i];
    float d = sqrtf(dx * dx + dy * dy);
    w = d > w ? d : w;
  }
  if (worst) {
    *worst = w;
  }
  return true;
}

void touch_cal_get(touch_cal_t* c) {
  *c = cal;
}

void touch_cal_set(const touch_cal_t* c, bool save) {
  cal = *c;
  if (save) {
    touch_cal_t s = flipped ? turned(c) : *c;  // (kept the shared way: not turned)
    nvs_handle_t n;
    if (boardcfg_open("touch", NVS_READWRITE, &n) == ESP_OK) {
      nvs_set_blob(n, "cal", &s, sizeof s);
      nvs_set_u16(n, "w", W);
      nvs_set_u16(n, "h", H);
      saved = nvs_commit(n) == ESP_OK;
      nvs_close(n);
    }
  }
}
