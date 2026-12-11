#include "touch.h"

#include <math.h>

#include "board.h"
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
  nvs_handle_t n;
  size_t len = sizeof cal;
  if (nvs_open("touch", NVS_READONLY, &n) == ESP_OK) {
    saved = nvs_get_blob(n, "cal", &cal, &len) == ESP_OK && len == sizeof cal;
    nvs_close(n);
  }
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

// solves [rx ry 1] . (p, q, r) = s for the three points (Cramer's rule)
static bool solve(const int rx[3], const int ry[3], const int s[3], float* p, float* q, float* r) {
  float det = (float)rx[0] * (ry[1] - ry[2]) - (float)ry[0] * (rx[1] - rx[2]) + ((float)rx[1] * ry[2] - (float)rx[2] * ry[1]);
  if (fabsf(det) < 1) {
    return false;
  }
  *p = ((float)s[0] * (ry[1] - ry[2]) - (float)ry[0] * (s[1] - s[2]) + ((float)s[1] * ry[2] - (float)s[2] * ry[1])) / det;
  *q = ((float)rx[0] * (s[1] - s[2]) - (float)s[0] * (rx[1] - rx[2]) + ((float)rx[1] * s[2] - (float)rx[2] * s[1])) / det;
  *r = ((float)rx[0] * ((float)ry[1] * s[2] - (float)ry[2] * s[1]) - (float)ry[0] * ((float)rx[1] * s[2] - (float)rx[2] * s[1]) +
        (float)s[0] * ((float)rx[1] * ry[2] - (float)rx[2] * ry[1])) /
       det;
  return true;
}

bool touch_cal_solve(const int sx[3], const int sy[3], const int rx[3], const int ry[3], touch_cal_t* c) {
  return solve(rx, ry, sx, &c->a, &c->b, &c->c) && solve(rx, ry, sy, &c->d, &c->e, &c->f);
}

void touch_cal_set(const touch_cal_t* c, bool save) {
  cal = *c;
  if (save) {
    nvs_handle_t n;
    if (nvs_open("touch", NVS_READWRITE, &n) == ESP_OK) {
      nvs_set_blob(n, "cal", &cal, sizeof cal);
      nvs_commit(n);
      nvs_close(n);
      saved = true;
    }
  }
}
