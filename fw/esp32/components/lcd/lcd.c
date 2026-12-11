// The display over SPI (40MHz): its controller's ID read back first (MISO), then its start-up sequence, from
// TFT_eSPI's (Bodmer, FreeBSD license) for the same panels, as Freenove sets them up: BGR, colors inverted.
#include "lcd.h"

#include "board.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define HOST SPI2_HOST
#define CHUNK (480 * 16)  // pixels in each of the two DMA buffers
#define DELAY 0x80        // in a sequence's length: wait 120ms after it

static const char* TAG = "lcd";
static spi_device_handle_t dev;
static int W, H;
static uint16_t* buf[2];

// command, length (| DELAY), data. MADCTL's value is filled in (landscape: MV | BGR, or turned: MX | MY | MV | BGR)
#define MADCTL 0xFF
static const uint8_t ili9341[] = {
    0xCF, 3, 0x00, 0xC1, 0x30, 0xED, 4, 0x64, 0x03, 0x12, 0x81, 0xE8, 3, 0x85, 0x00, 0x78, 0xCB, 5, 0x39, 0x2C, 0x00,
    0x34, 0x02, 0xF7, 1, 0x20, 0xEA, 2, 0x00, 0x00, 0xC0, 1, 0x10, 0xC1, 1, 0x00, 0xC5, 2, 0x30, 0x30, 0xC7, 1, 0xB7,
    0x3A, 1, 0x55, 0x36, 1, MADCTL, 0xB1, 2, 0x00, 0x1A, 0xB6, 3, 0x08, 0x82, 0x27, 0xF2, 1, 0x00, 0x26, 1, 0x01,
    0xE0, 15, 0x0F, 0x2A, 0x28, 0x08, 0x0E, 0x08, 0x54, 0xA9, 0x43, 0x0A, 0x0F, 0x00, 0x00, 0x00, 0x00,
    0xE1, 15, 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2B, 0x56, 0x3C, 0x05, 0x10, 0x0F, 0x3F, 0x3F, 0x0F,
    0x21, 0, 0x11, DELAY, 0x29, DELAY, 0x00};
static const uint8_t st7796[] = {
    0x11, DELAY, 0xF0, 1, 0xC3, 0xF0, 1, 0x96, 0x36, 1, MADCTL, 0x3A, 1, 0x55, 0xB4, 1, 0x01, 0xB6, 3, 0x80, 0x02,
    0x3B, 0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33, 0xC1, 1, 0x06, 0xC2, 1, 0xA7, 0xC5, 1 | DELAY, 0x18,
    0xE0, 14, 0xF0, 0x09, 0x0B, 0x06, 0x04, 0x15, 0x2F, 0x54, 0x42, 0x3C, 0x17, 0x14, 0x18, 0x1B,
    0xE1, 14 | DELAY, 0xE0, 0x09, 0x0B, 0x06, 0x04, 0x03, 0x2B, 0x43, 0x42, 0x3B, 0x16, 0x14, 0x17, 0x1B,
    0xF0, 1, 0x3C, 0xF0, 1, 0x69, 0x21, 0, 0x29, DELAY, 0x00};

static void pre(spi_transaction_t* t) {
  gpio_set_level(PIN_LCD_DC, (int)(intptr_t)t->user);
}

static void add_device(int hz) {
  spi_device_interface_config_t c = {
      .clock_speed_hz = hz, .mode = 0, .spics_io_num = PIN_LCD_CS, .queue_size = 2, .pre_cb = pre};
  ESP_ERROR_CHECK(spi_bus_add_device(HOST, &c, &dev));
}

static void cmd(uint8_t c, const uint8_t* d, int n) {
  spi_transaction_t t = {.length = 8, .flags = SPI_TRANS_USE_TXDATA, .tx_data = {c}, .user = (void*)0};
  spi_device_polling_transmit(dev, &t);
  if (n) {
    spi_transaction_t u = {.length = 8 * n, .tx_buffer = d, .user = (void*)1};
    spi_device_polling_transmit(dev, &u);
  }
}

static void run(const uint8_t* s, uint8_t madctl) {
  while (*s) {
    uint8_t c = *s++, n = *s & 0x7F, wait = *s++ & DELAY;
    uint8_t d[16];
    for (int i = 0; i < n; i++) {
      d[i] = s[i] == MADCTL ? madctl : s[i];
    }
    cmd(c, d, n);
    s += n;
    if (wait) {
      vTaskDelay(pdMS_TO_TICKS(120));
    }
  }
}

// RDDID4 (0xD3): a dummy byte, then 00 93 41 (ILI9341) or 00 77 96 (ST7796). Read slowly, CS held across.
static void read_cmd(uint8_t cmd, uint8_t* rx, int n) {
  spi_device_acquire_bus(dev, portMAX_DELAY);
  spi_transaction_t t = {
      .length = 8, .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_CS_KEEP_ACTIVE, .tx_data = {cmd}, .user = (void*)0};
  spi_device_polling_transmit(dev, &t);
  spi_transaction_t r = {.length = 8 * n, .rxlength = 8 * n, .rx_buffer = rx, .user = (void*)1};
  spi_device_polling_transmit(dev, &r);
  spi_device_release_bus(dev);
}

// RDDID4 (0xD3): 00 93 41 on an ILI9341, 00 77 96 on an ST7796, after a dummy (which panel takes a bit, which a byte).
// The 4"'s MISO is slow to fall, smearing each one into the next bit (77 96 reads 7f df): so the first byte that isn't
// 0 is matched by its top nibble.
static lcd_type_t read_id(uint32_t* raw) {
  uint8_t rx[4] = {0};
  read_cmd(0xD3, rx, 4);
  *raw = (uint32_t)rx[0] << 24 | rx[1] << 16 | rx[2] << 8 | rx[3];
  for (int i = 0; i < 4; i++) {
    if (rx[i] && rx[i] != 0xFF) {
      int n = rx[i] >> 4;
      return n == 7 ? LCD_ST7796 : n == 9 || n == 0xD ? LCD_ILI9341
                                                      : LCD_NONE;
    }
  }
  return LCD_NONE;
}

lcd_type_t lcd_init(bool flip) {
  gpio_config_t g = {.pin_bit_mask = 1ULL << PIN_LCD_DC | 1ULL << PIN_LCD_BL, .mode = GPIO_MODE_OUTPUT};
  gpio_config(&g);
  lcd_backlight(false);
  spi_bus_config_t b = {.sclk_io_num = PIN_LCD_SCK, .mosi_io_num = PIN_LCD_MOSI, .miso_io_num = PIN_LCD_MISO, .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = CHUNK * 2};
  ESP_ERROR_CHECK(spi_bus_initialize(HOST, &b, SPI_DMA_CH_AUTO));

  add_device(1 * 1000 * 1000);  // slowly, to read its ID
  cmd(0x01, NULL, 0);           // software reset
  vTaskDelay(pdMS_TO_TICKS(150));
  uint32_t id;
  lcd_type_t type = read_id(&id);
  spi_bus_remove_device(dev);
  add_device(40 * 1000 * 1000);
  ESP_LOGI(TAG, "ID %08lx: %s", (unsigned long)id, type == LCD_ILI9341 ? "ILI9341" : type == LCD_ST7796 ? "ST7796"
                                                                                                        : "?");
#ifdef LCD_DEFAULT_ST7796
  if (type == LCD_NONE) {
    type = LCD_ST7796;
  }
#else
  if (type == LCD_NONE) {
    type = LCD_ILI9341;  // (unread: the 2.8"'s, the more forgiving start-up)
  }
#endif
  W = type == LCD_ST7796 ? 480 : 320;
  H = type == LCD_ST7796 ? 320 : 240;
  run(type == LCD_ST7796 ? st7796 : ili9341, flip ? 0xE8 : 0x28);
  for (int i = 0; i < 2; i++) {
    buf[i] = heap_caps_malloc(CHUNK * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  }
  return type;
}

int lcd_width(void) {
  return W;
}

int lcd_height(void) {
  return H;
}

void lcd_backlight(bool on) {
  gpio_set_level(PIN_LCD_BL, on);
}

void lcd_draw(int x, int y, int w, int h, const uint16_t* px, int stride) {
  if (w <= 0 || h <= 0) {
    return;
  }
  uint8_t ca[4] = {x >> 8, x, (x + w - 1) >> 8, x + w - 1};
  uint8_t ra[4] = {y >> 8, y, (y + h - 1) >> 8, y + h - 1};
  cmd(0x2A, ca, 4);
  cmd(0x2B, ra, 4);
  cmd(0x2C, NULL, 0);
  // rows into the two DMA buffers by turns (each byte-swapped: the panel takes the high byte first), one copied while
  // the other is sent
  int rows = CHUNK / w, b = 0, pending = 0;
  spi_transaction_t t[2], *done;
  for (int r = 0; r < h; r += rows) {
    int n = rows < h - r ? rows : h - r;
    if (pending == 2) {
      spi_device_get_trans_result(dev, &done, portMAX_DELAY);
      pending--;
    }
    uint16_t* o = buf[b];
    for (int i = 0; i < n; i++) {
      const uint16_t* s = px + (r + i) * stride;
      for (int j = 0; j < w; j++) {
        *o++ = __builtin_bswap16(s[j]);
      }
    }
    t[b] = (spi_transaction_t){.length = n * w * 16, .tx_buffer = buf[b], .user = (void*)1};
    spi_device_queue_trans(dev, &t[b], portMAX_DELAY);
    pending++;
    b ^= 1;
  }
  while (pending--) {
    spi_device_get_trans_result(dev, &done, portMAX_DELAY);
  }
}
