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

bool touch_read_raw(int* rx, int* ry) {
  // TD_STATUS (fingers), then the first finger: XH (its event in the top 2 bits), XL, YH, YL
  uint8_t r = 0x02, p[5];
  if (!dev || i2c_master_transmit_receive(dev, &r, 1, p, 5, 20) != ESP_OK) {
    return false;
  }
  int n = p[0] & 0x0F;
  if (n < 1 || n > 2 || p[1] >> 6 == 1) {  // (event 1: lifted)
    return false;
  }
  *rx = (p[1] & 0x0F) << 8 | p[2];
  *ry = (p[3] & 0x0F) << 8 | p[4];
  return true;
}

static int inj_x, inj_y;
static int64_t inj_until;

void touch_inject(int x, int y, int ms) {
  inj_x = x;
  inj_y = y;
  inj_until = esp_timer_get_time() + ms * 1000LL;
}

bool touch_read(int* x, int* y) {
  if (esp_timer_get_time() < inj_until) {
    *x = inj_x;
    *y = inj_y;
    return true;
  }
  int rx, ry;
  if (!touch_read_raw(&rx, &ry)) {
    return false;
  }
  int sx = (int)lroundf(cal.a * rx + cal.b * ry + cal.c), sy = (int)lroundf(cal.d * rx + cal.e * ry + cal.f);
  *x = sx < 0 ? 0 : sx >= W ? W - 1
                            : sx;
  *y = sy < 0 ? 0 : sy >= H ? H - 1
                            : sy;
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
