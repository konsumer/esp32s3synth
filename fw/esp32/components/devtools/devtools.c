#include "devtools.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MAX_CMDS 48
#define MAX_ARGS 12

typedef struct {
  const char *name, *args, *help;
  devtools_fn_t fn;
} cmd_t;

static cmd_t cmds[MAX_CMDS];
static int n_cmds;
static const uint16_t* screen;
static int screen_w, screen_h;

void devtools_printf(const char* fmt, ...) {
  char line[256];
  line[0] = '=';
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line + 1, sizeof line - 2, fmt, ap);
  va_end(ap);
  strcat(line, "\n");
  fputs(line, stdout);  // (one call: a log line can't land in the middle)
}

void devtools_cmd(const char* name, const char* args, const char* help, devtools_fn_t fn) {
  if (n_cmds < MAX_CMDS) {
    cmds[n_cmds++] = (cmd_t){name, args ? args : "", help, fn};
  }
}

void devtools_screen(const uint16_t* px, int w, int h) {
  screen = px;
  screen_w = w;
  screen_h = h;
}

// ------------------------------------------------------------------------------------------ built in ---

static const char* help(int argc, char** argv) {
  for (int i = 0; i < n_cmds; i++) {
    devtools_printf("%s%s%s: %s", cmds[i].name, cmds[i].args[0] ? " " : "", cmds[i].args, cmds[i].help);
  }
  return NULL;
}

static void base64_line(const uint8_t* b, int n) {
  static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  char s[200];
  int k = 0;
  for (int i = 0; i < n; i += 3) {
    uint32_t v = b[i] << 16 | (i + 1 < n ? b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
    s[k++] = A[v >> 18 & 63];
    s[k++] = A[v >> 12 & 63];
    s[k++] = i + 1 < n ? A[v >> 6 & 63] : '=';
    s[k++] = i + 2 < n ? A[v & 63] : '=';
  }
  s[k] = 0;
  devtools_printf("%s", s);
}

// the screen in runs: (count - 1, then the color, low byte first), 3 bytes each, 96 bytes a line
static const char* screenshot(int argc, char** argv) {
  if (!screen) {
    return "no screen";
  }
  devtools_printf("SHOT %d %d", screen_w, screen_h);
  uint8_t b[96];
  int k = 0, n = screen_w * screen_h;
  for (int i = 0; i < n;) {
    uint16_t c = screen[i];
    int run = 1;
    while (i + run < n && run < 256 && screen[i + run] == c) {
      run++;
    }
    b[k++] = run - 1;
    b[k++] = c & 0xFF;
    b[k++] = c >> 8;
    i += run;
    if (k == sizeof b) {
      base64_line(b, k);
      k = 0;
    }
  }
  if (k) {
    base64_line(b, k);
  }
  return NULL;
}

static const char* log_level(int argc, char** argv) {
  static const char* L[] = {"none", "error", "warn", "info", "debug", "verbose"};
  if (argc != 3) {
    return "log <tag|*> <none|error|warn|info|debug|verbose>";
  }
  for (int i = 0; i < 6; i++) {
    if (!strcmp(argv[2], L[i])) {
      esp_log_level_set(argv[1], (esp_log_level_t)i);
      return NULL;
    }
  }
  return "no such level";
}

static const char* heap(int argc, char** argv) {
  devtools_printf("internal %u free (%u largest), PSRAM %u free",
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  return NULL;
}

static const char* version(int argc, char** argv) {
  const esp_app_desc_t* d = esp_app_get_description();
  devtools_printf("%s %s (%s %s), ESP-IDF %s, up %llds", d->project_name, d->version, d->date, d->time, d->idf_ver,
                  esp_timer_get_time() / 1000000);
  return NULL;
}

// a GPIO's level, or (with a level) setting it: an output from then on
static const char* gpio_cmd(int argc, char** argv) {
  if (argc < 2) {
    return "gpio <pin> [0|1]";
  }
  int pin = atoi(argv[1]);
  if (!GPIO_IS_VALID_GPIO(pin)) {
    return "no such pin";
  }
  if (argc > 2) {
    gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT);
    gpio_set_level(pin, atoi(argv[2]));
  }
  devtools_printf("%d", gpio_get_level(pin));
  return NULL;
}

static const char* reboot(int argc, char** argv) {
  devtools_printf("OK");
  fflush(stdout);
  vTaskDelay(pdMS_TO_TICKS(50));
  esp_restart();
  return NULL;
}

// ----------------------------------------------------------------------------------------- the task ---

static void run(char* line) {
  char* argv[MAX_ARGS];
  int argc = 0;
  for (char* t = strtok(line, " \t"); t && argc < MAX_ARGS; t = strtok(NULL, " \t")) {
    argv[argc++] = t;
  }
  if (!argc) {
    return;
  }
  for (int i = 0; i < n_cmds; i++) {
    if (!strcmp(cmds[i].name, argv[0])) {
      const char* err = cmds[i].fn(argc, argv);
      if (err) {
        devtools_printf("ERR %s", err);
      } else {
        devtools_printf("OK");
      }
      return;
    }
  }
  devtools_printf("ERR no such command (help: all of them)");
}

static void task(void* arg) {
  char line[256];
  int n = 0;
  for (;;) {
    uint8_t c;
    if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) {
      continue;
    }
    if (c == '\r' || c == '\n') {
      line[n] = 0;
      if (n) {
        run(line);
      }
      n = 0;
    } else if (n < (int)sizeof line - 1) {
      line[n++] = c;
    }
  }
}

void devtools_start(void) {
  usb_serial_jtag_driver_config_t c = {.rx_buffer_size = 512, .tx_buffer_size = 4096};
  if (usb_serial_jtag_driver_install(&c) != ESP_OK) {
    return;
  }
  usb_serial_jtag_vfs_use_driver();  // (the logs through it too, so they and the answers don't collide)
  devtools_cmd("help", NULL, "the commands", help);
  devtools_cmd("screenshot", NULL, "the screen (see devtool.py shot)", screenshot);
  devtools_cmd("log", "<tag|*> <level>", "a log level (none, error, warn, info, debug, verbose)", log_level);
  devtools_cmd("heap", NULL, "free memory", heap);
  devtools_cmd("version", NULL, "this firmware, and how long it's been up", version);
  devtools_cmd("gpio", "<pin> [0|1]", "a pin's level, or set it (an output then)", gpio_cmd);
  devtools_cmd("reboot", NULL, "start again", reboot);
  xTaskCreate(task, "devtools", 6144, NULL, 3, NULL);
}
