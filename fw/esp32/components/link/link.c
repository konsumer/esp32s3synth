#include "link.h"

#include <string.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define UART UART_NUM_1

static const char* TAG = "link";
static SemaphoreHandle_t lock;
static bool ok;
static int version = -1;
static uint8_t seq;
static int baud;
static link_event_t injected[32];
static int n_injected;
static portMUX_TYPE inj_mux = portMUX_INITIALIZER_UNLOCKED;

// the UART on the one wire: TX open drain and RX on IO2 (its own bytes come back: dropped)
void link_uart(int rate) {
  if (!lock) {
    lock = xSemaphoreCreateMutex();
    uart_driver_install(UART, 1024, 0, 0, NULL, 0);
  }
  if (rate == baud) {
    return;
  }
  uart_config_t c = {
      .baud_rate = rate, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT};
  uart_param_config(UART, &c);
  uart_set_pin(UART, PIN_LINK, PIN_LINK, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
  gpio_set_direction(PIN_LINK, GPIO_MODE_INPUT_OUTPUT_OD);  // (open drain, and heard back)
  gpio_pullup_en(PIN_LINK);
  baud = rate;
}

// sends n bytes and drops their echo. False: the echo was wrong (something else held the wire).
bool link_send_raw(const uint8_t* b, int n) {
  uart_flush_input(UART);
  uart_write_bytes(UART, b, n);
  uint8_t e[64];
  for (int i = 0; i < n;) {
    int k = n - i < (int)sizeof e ? n - i : (int)sizeof e;
    int got = uart_read_bytes(UART, e, k, pdMS_TO_TICKS(20 + k * 10000 / baud));
    if (got != k || memcmp(e, b + i, k)) {
      return false;
    }
    i += k;
  }
  return true;
}

// reads n bytes, waiting up to ms for the first and then n's time
int link_read_raw(uint8_t* b, int n, int ms) {
  return uart_read_bytes(UART, b, n, pdMS_TO_TICKS(ms + 1) + pdMS_TO_TICKS(n * 10000 / baud));
}

void link_reset(bool boot) {
  gpio_config_t g = {.pin_bit_mask = 1ULL << PIN_CH32_RST, .mode = GPIO_MODE_OUTPUT_OD};
  gpio_config(&g);
  // BOOT0 is LINK: held low through the reset, the app; left high (idle), the ROM's bootloader
  if (!boot) {  // (gpio_config takes the pin from the UART: a plain GPIO, driven low)
    gpio_config_t l = {.pin_bit_mask = 1ULL << PIN_LINK, .mode = GPIO_MODE_OUTPUT_OD, .pull_up_en = 1};
    gpio_config(&l);
    gpio_set_level(PIN_LINK, 0);
  }
  gpio_set_level(PIN_CH32_RST, 0);
  vTaskDelay(pdMS_TO_TICKS(2));
  gpio_set_level(PIN_CH32_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(20));
  if (!boot) {
    int rate = baud;
    baud = 0;  // (the pin's given back to the UART)
    link_uart(rate ? rate : LINK_BAUD);
  }
  vTaskDelay(pdMS_TO_TICKS(boot ? 50 : 30));
}

// asks cmd with data, and reads its answer into ans (up to LINK_MAX_DATA). Returns its length, or -1.
// (wait: ms for the answer to start: I2C and SPI take longer)
static int ask_wait(uint8_t cmd, const uint8_t* data, int n, uint8_t* ans, int wait) {
  uint8_t f[LINK_MAX_DATA + 4];
  f[0] = LINK_ASK;
  f[1] = cmd;
  f[2] = (uint8_t)n;
  memcpy(f + 3, data, n);
  uint8_t crc = 0;
  for (int i = 1; i < n + 3; i++) {
    crc = link_crc(crc, f[i]);
  }
  f[n + 3] = crc;
  if (!lock) {
    return -1;  // (not started)
  }
  xSemaphoreTake(lock, portMAX_DELAY);
  int len = -1;
  if (link_send_raw(f, n + 4)) {
    uint8_t h[3];
    if (link_read_raw(h, 3, wait) == 3 && h[0] == LINK_ANSWER && h[1] == cmd) {
      uint8_t rest[LINK_MAX_DATA + 1];
      if (link_read_raw(rest, h[2] + 1, 2) == h[2] + 1) {
        crc = link_crc(link_crc(0, h[1]), h[2]);
        for (int i = 0; i < h[2]; i++) {
          crc = link_crc(crc, rest[i]);
        }
        if (crc == rest[h[2]]) {
          memcpy(ans, rest, h[2]);
          len = h[2];
        }
      }
    }
  }
  xSemaphoreGive(lock);
  return len;
}

static int ask(uint8_t cmd, const uint8_t* data, int n, uint8_t* ans) {
  return ask_wait(cmd, data, n, ans, LINK_TIMEOUT_MS + 2);
}

static bool hello(void) {
  uint8_t a[LINK_MAX_DATA];
  for (int i = 0; i < 3; i++) {
    if (ask(LINK_HELLO, NULL, 0, a) >= 4 && a[0] == LINK_ID && a[1] == LINK_PROTOCOL) {
      version = a[2] | a[3] << 8;
      return true;
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  return false;
}

bool link_start(bool update) {
  link_uart(LINK_BAUD);
  link_reset(false);
  ok = hello();
  if (ok) {
    ESP_LOGI(TAG, "CH32V203 firmware %d", version);
  } else {
    ESP_LOGW(TAG, "the CH32V203 didn't answer (blank, or no host board)");
  }
  if (update && (!ok || version != LINK_FW_VERSION)) {
    ESP_LOGI(TAG, "flashing the CH32V203 (firmware %d)", LINK_FW_VERSION);
    if (ch32_flash(NULL, 0)) {
      ok = hello();
    }
  }
  return ok;
}

bool link_ok(void) {
  return ok;
}

int link_version(void) {
  return version;
}

void link_inject(const link_event_t* e) {
  portENTER_CRITICAL(&inj_mux);
  if (n_injected < (int)(sizeof injected / sizeof *injected)) {
    injected[n_injected++] = *e;
  }
  portEXIT_CRITICAL(&inj_mux);
}

int link_ask(uint8_t cmd, const uint8_t* data, int n, uint8_t* ans) {
  return ask(cmd, data, n, ans);
}

int link_poll(link_event_t* ev, int max) {
  int k = 0;
  portENTER_CRITICAL(&inj_mux);
  while (k < n_injected && k < max) {
    ev[k] = injected[k];
    k++;
  }
  memmove(injected, injected + k, (n_injected - k) * sizeof *injected);
  n_injected -= k;
  portEXIT_CRITICAL(&inj_mux);
  if (!ok) {
    return k;
  }
  uint8_t a[LINK_MAX_DATA];
  int n = ask(LINK_POLL, &seq, 1, a);
  if (n < LINK_KNOBS) {
    return k;
  }
  seq++;  // (asked again with the same number, it answers the same: nothing's lost if its answer was)
  for (int i = 0; i < LINK_KNOBS && k < max; i++) {
    if (a[i]) {
      ev[k++] = (link_event_t){.kind = LINK_TURN, .id = (uint8_t)i, .turn = (int8_t)a[i]};
    }
  }
  for (int i = LINK_KNOBS; i + 1 < n && k < max; i += 2) {
    link_event_t e = {.id = a[i + 1], .b = a[i + 1]};
    switch (a[i]) {
      case LINK_EV_DOWN:
        e.kind = LINK_DOWN;
        break;
      case LINK_EV_UP:
        e.kind = LINK_UP;
        break;
      case LINK_EV_MIDI:
        e.kind = LINK_MIDI_IN;
        break;
      case LINK_EV_USB_MIDI:
        e.kind = LINK_USB_MIDI_IN;
        break;
      case LINK_EV_USB:
        e.kind = LINK_USB;
        break;
      case LINK_EV_PIN:
        e.kind = LINK_PIN;
        e.id = a[i + 1] & 0x7F;
        e.b = a[i + 1] >> 7;
        break;
      case LINK_EV_UART:
        e.kind = LINK_UART_IN;
        break;
      default:
        continue;
    }
    ev[k++] = e;
  }
  return k;
}

bool link_state(uint8_t bits[(LINK_SWITCHES + 7) / 8]) {
  uint8_t a[LINK_MAX_DATA];
  if (ask(LINK_STATE, NULL, 0, a) < (LINK_SWITCHES + 7) / 8) {
    return false;
  }
  memcpy(bits, a, (LINK_SWITCHES + 7) / 8);
  return true;
}

static bool out(uint8_t cmd, const uint8_t* b, int n) {
  uint8_t a[LINK_MAX_DATA];
  while (n > 0) {
    int k = n < LINK_MAX_DATA ? n : LINK_MAX_DATA;
    if (ask(cmd, b, k, a) < 1) {
      return false;
    }
    b += k;
    n -= k;
  }
  return true;
}

bool link_midi_out(const uint8_t* b, int n) {
  return out(LINK_MIDI_OUT, b, n);
}

bool link_usb_midi_out(const uint8_t* b, int n) {
  return out(LINK_USB_MIDI_OUT, b, n);
}

bool link_leds(int first, const uint8_t* rgb, int n) {
  uint8_t d[LINK_MAX_DATA], a[LINK_MAX_DATA];
  while (n > 0) {
    int k = n < (LINK_MAX_DATA - 1) / 3 ? n : (LINK_MAX_DATA - 1) / 3;
    d[0] = (uint8_t)first;
    memcpy(d + 1, rgb, k * 3);
    if (ask(LINK_LEDS, d, 1 + k * 3, a) < 0) {
      return false;
    }
    first += k;
    rgb += k * 3;
    n -= k;
  }
  return true;
}

bool link_sync_pulse(int ms) {
  uint8_t d[2] = {LINK_SYNC_PULSE, (uint8_t)ms}, a[LINK_MAX_DATA];
  return ask(LINK_SYNC, d, 2, a) >= 0;
}

bool link_sync_clock(float bpm, int ppq, int ms) {
  int t = (int)(bpm * 10 + 0.5f);
  uint8_t d[5] = {LINK_SYNC_CLOCK, (uint8_t)t, (uint8_t)(t >> 8), (uint8_t)ppq, (uint8_t)ms}, a[LINK_MAX_DATA];
  return ask(LINK_SYNC, d, 5, a) >= 0;
}

bool link_sync_stop(void) {
  uint8_t d[1] = {LINK_SYNC_STOP}, a[LINK_MAX_DATA];
  return ask(LINK_SYNC, d, 1, a) >= 0;
}

bool link_set(uint8_t setting, uint8_t value) {
  uint8_t d[2] = {setting, value}, a[LINK_MAX_DATA];
  return ask(LINK_SET, d, 2, a) >= 0;
}

bool link_pins(link_pin_info_t info[LINK_SPARE_PINS]) {
  uint8_t a[LINK_MAX_DATA];
  if (ask(LINK_PINS, NULL, 0, a) < 3 * LINK_SPARE_PINS) {
    return false;
  }
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    info[p] = (link_pin_info_t){(char)a[3 * p], a[3 * p + 1], a[3 * p + 2]};
  }
  return true;
}

bool link_pin_mode(int pin, int mode) {
  uint8_t d[2] = {(uint8_t)pin, (uint8_t)mode}, a[LINK_MAX_DATA];
  return ask(LINK_PIN_MODE, d, 2, a) >= 0;
}

bool link_pin_write(int pin, int value) {
  uint8_t d[2] = {(uint8_t)pin, (uint8_t)value}, a[LINK_MAX_DATA];
  return ask(LINK_PIN_WRITE, d, 2, a) >= 0;
}

int link_pin_read(void) {
  uint8_t a[LINK_MAX_DATA];
  return ask(LINK_PIN_READ, NULL, 0, a) >= 1 ? a[0] : -1;
}

bool link_analog_read(uint16_t v[LINK_SPARE_PINS]) {
  uint8_t a[LINK_MAX_DATA];
  if (ask(LINK_ANALOG_READ, NULL, 0, a) < 2 * LINK_SPARE_PINS) {
    return false;
  }
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    v[p] = (uint16_t)(a[2 * p] | a[2 * p + 1] << 8);
  }
  return true;
}

bool link_i2c_config(int speed) {
  uint8_t d[1] = {(uint8_t)speed}, a[LINK_MAX_DATA];
  return ask(LINK_I2C_CONFIG, d, 1, a) >= 0;
}

int link_i2c(uint8_t addr, const uint8_t* w, int nw, uint8_t* r, int nr) {
  if (nw > LINK_I2C_MAX || nr > LINK_I2C_MAX) {
    return -1;
  }
  uint8_t d[2 + LINK_I2C_MAX], a[LINK_MAX_DATA];
  d[0] = addr;
  d[1] = (uint8_t)nr;
  memcpy(d + 2, w, nw);
  int n = ask_wait(LINK_I2C, d, 2 + nw, a, 20);
  if (n < 1) {
    return -1;
  }
  if (a[0] == LINK_I2C_OK && n >= 1 + nr) {
    memcpy(r, a + 1, nr);
  }
  return a[0];
}

bool link_spi_config(int mode, int clock, bool cs) {
  uint8_t d[3] = {(uint8_t)mode, (uint8_t)clock, cs}, a[LINK_MAX_DATA];
  return ask(LINK_SPI_CONFIG, d, mode == 0xFF ? 1 : 3, a) >= 0;
}

bool link_spi(const uint8_t* w, uint8_t* r, int n) {
  uint8_t a[LINK_MAX_DATA];
  if (n > 128) {
    return false;
  }
  if (ask_wait(LINK_SPI, w, n, a, 10) != n) {
    return false;
  }
  if (r) {
    memcpy(r, a, n);
  }
  return true;
}

bool link_uart_config(uint32_t baud) {
  uint8_t d[3] = {(uint8_t)baud, (uint8_t)(baud >> 8), (uint8_t)(baud >> 16)}, a[LINK_MAX_DATA];
  return ask(LINK_UART_CONFIG, d, 3, a) >= 0;
}

bool link_uart_out(const uint8_t* b, int n) {
  return out(LINK_UART_OUT, b, n);
}
