// The CH32V203's ROM bootloader, over LINK (its USART1, 115200 8N1): WCH's serial ISP protocol, as documented by the
// open tools that speak it (wchisp, wch-isp: not copied, written from the protocol). Not checked on hardware yet.
//
// A request: 0x57 0xAB, the command, its data's length (2 bytes, little-endian), the data, then the sum of the
// command, length and data (8 bits). An answer: 0x55 0xAA, the command, a status (0: done), the length (2), the data,
// the same kind of sum. Flashed data is XORed with an 8-byte key made from the chip's UID and its ID.
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link.h"

#define ISP_BAUD 115200
#define ISP_IDENTIFY 0xA1
#define ISP_END 0xA2
#define ISP_KEY 0xA3
#define ISP_ERASE 0xA4
#define ISP_PROGRAM 0xA5
#define ISP_VERIFY 0xA6
#define ISP_READ_CONFIG 0xA7
#define CHUNK 56  // bytes of firmware a program/verify request (a multiple of 8: the key's length)
#define FLASH_MAX (64 * 1024)

void link_uart(int rate);
bool link_send_raw(const uint8_t* b, int n);
int link_read_raw(uint8_t* b, int n, int ms);

#if HAVE_CH32_BIN
extern const uint8_t ch32_bin_start[] asm("_binary_firmware_bin_start");
extern const uint8_t ch32_bin_end[] asm("_binary_firmware_bin_end");
#endif

static const char* TAG = "ch32isp";
static ch32_progress_t progress;
static char error[80];

// a failure: logged, and kept for ch32_flash_error
#define FAIL(...)                               \
  do {                                          \
    snprintf(error, sizeof error, __VA_ARGS__); \
    ESP_LOGE(TAG, "%s", error);                 \
  } while (0)

static void step(int percent, const char* what) {
  if (progress) {
    progress(percent, what);
  }
}

void ch32_flash_progress(ch32_progress_t cb) {
  progress = cb;
}

const char* ch32_flash_error(void) {
  return error;
}

// a request; its answer's data into ans (up to max). Returns its length, or -1 (no answer, or it said no).
static int isp(uint8_t cmd, const uint8_t* d, int n, uint8_t* ans, int max, int ms) {
  uint8_t f[CHUNK + 16];
  f[0] = 0x57;
  f[1] = 0xAB;
  f[2] = cmd;
  f[3] = (uint8_t)n;
  f[4] = (uint8_t)(n >> 8);
  memcpy(f + 5, d, n);
  uint8_t sum = 0;
  for (int i = 2; i < n + 5; i++) {
    sum += f[i];
  }
  f[n + 5] = sum;
  if (!link_send_raw(f, n + 6)) {
    return -1;
  }
  uint8_t h[6];
  if (link_read_raw(h, 6, ms) != 6 || h[0] != 0x55 || h[1] != 0xAA || h[2] != cmd) {
    return -1;
  }
  int len = h[4] | h[5] << 8;
  uint8_t r[64];
  if (len > (int)sizeof r - 1 || link_read_raw(r, len + 1, 10) != len + 1) {
    return -1;
  }
  sum = h[2] + h[3] + h[4] + h[5];
  for (int i = 0; i < len; i++) {
    sum += r[i];
  }
  if (sum != r[len] || h[3] != 0) {
    return -1;
  }
  memcpy(ans, r, len < max ? len : max);
  return len;
}

bool ch32_flash(const uint8_t* bin, int len) {
#if HAVE_CH32_BIN
  if (!bin) {
    bin = ch32_bin_start;
    len = ch32_bin_end - ch32_bin_start;
  }
#endif
  if (!bin || len <= 0 || len > FLASH_MAX) {
    FAIL("no firmware to flash (build fw/ch32, then this)");
    return false;
  }
  error[0] = 0;
  step(0, "starting its bootloader");
  link_uart(ISP_BAUD);
  link_reset(true);
  uint8_t a[64];
  bool ok = false;

  // identify: its chip ID and family (0x19: CH32V20x)
  uint8_t id[18] = {0, 0};
  memcpy(id + 2, "MCU ISP & WCH.CN", 16);
  if (isp(ISP_IDENTIFY, id, sizeof id, a, sizeof a, 100) < 2) {
    FAIL("no answer from its bootloader");
    goto done;
  }
  uint8_t chip = a[0], family = a[1];
  ESP_LOGI(TAG, "chip 0x%02x, family 0x%02x", chip, family);

  // its configuration: the option bytes (12), the bootloader's version (4), then its UID (8)
  uint8_t rc[2] = {0x1F, 0x00};
  int n = isp(ISP_READ_CONFIG, rc, 2, a, sizeof a, 100);
  if (n < 26) {
    FAIL("no configuration");
    goto done;
  }
  if (a[2] != 0xA5) {
    FAIL("read protected (RDPR 0x%02x): unprotect it with a WCH-LinkE (J7) first", a[2]);
    goto done;
  }
  uint8_t key[8], uid_sum = 0;
  for (int i = 0; i < 8; i++) {
    uid_sum += a[18 + i];
  }
  memset(key, uid_sum, 8);
  key[7] = (uint8_t)(uid_sum + chip);

  // the key: sent as 30 zero bytes (its seed), it answers the sum of the key's bytes
  uint8_t seed[30] = {0}, ksum = 0;
  for (int i = 0; i < 8; i++) {
    ksum += key[i];
  }
  if (isp(ISP_KEY, seed, sizeof seed, a, sizeof a, 100) < 1 || a[0] != ksum) {
    FAIL("key not accepted");
    goto done;
  }

  // erase (1KB sectors), then program and verify, CHUNK bytes at a time: the address (4), a pad byte, the data
  step(5, "erasing");
  int sectors = (len + 1023) / 1024;
  uint8_t e[4] = {(uint8_t)sectors, (uint8_t)(sectors >> 8), 0, 0};
  if (isp(ISP_ERASE, e, 4, a, sizeof a, 2000) < 0) {
    FAIL("erase failed");
    goto done;
  }
  for (int pass = 0; pass < 2; pass++) {
    uint8_t cmd = pass ? ISP_VERIFY : ISP_PROGRAM;
    for (int at = 0; at < len; at += CHUNK) {
      int k = len - at < CHUNK ? len - at : CHUNK;
      int padded = (k + 7) & ~7;
      uint8_t d[5 + CHUNK];
      d[0] = (uint8_t)at;
      d[1] = (uint8_t)(at >> 8);
      d[2] = (uint8_t)(at >> 16);
      d[3] = (uint8_t)(at >> 24);
      d[4] = 0;
      for (int i = 0; i < padded; i++) {
        d[5 + i] = (i < k ? bin[at + i] : 0xFF) ^ key[i % 8];
      }
      if ((at / CHUNK) % 16 == 0) {
        step(10 + (pass ? 45 : 0) + 45 * at / len, pass ? "verifying" : "writing");
      }
      if (isp(cmd, d, 5 + padded, a, sizeof a, 200) < 1 || a[0] != 0) {
        FAIL("%s failed at 0x%x", pass ? "verify" : "program", at);
        goto done;
      }
    }
    if (!pass) {  // (an empty program request at the end: the last block written)
      uint8_t d[5] = {(uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), 0, 0};
      isp(ISP_PROGRAM, d, 5, a, sizeof a, 200);
    }
  }
  uint8_t end[1] = {0};
  isp(ISP_END, end, 1, a, sizeof a, 100);
  ESP_LOGI(TAG, "flashed %d bytes", len);
  step(100, "done");
  ok = true;

done:
  link_uart(LINK_BAUD);
  link_reset(false);
  return ok;
}

bool ch32_have_firmware(void) {
#if HAVE_CH32_BIN
  return true;
#else
  return false;
#endif
}
