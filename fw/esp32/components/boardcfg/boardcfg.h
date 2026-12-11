// The board's own settings, kept in flash where every firmware can find them (fw/BOARD-DATA.md): an NVS partition
// labelled "board", the last 64KB of the 16MB flash (0xFF0000). Flashing a firmware doesn't touch it, so a setting
// made once (the touch calibration, the Wi-Fi network, the board's name) is there for the next firmware too.
//
// Namespaces (each firmware reads them; add your own data to your firmware's "nvs" partition, or the SD card):
//   touch  cal (blob: 6 floats a-f, screen x = a*rx + b*ry + c, y = d*rx + e*ry + f), w, h (u16: the screen it's for,
//          landscape, the screen board's USB-C at the left)
//   wifi   ssid, pass (strings)
//   board  name (string: this board's name, for Wi-Fi, Bluetooth, USB)
//   bt     (kept for Bluetooth: see BOARD-DATA.md)
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "nvs.h"

#define BOARDCFG_PARTITION "board"

// Starts it (nvs_flash_init_partition). False: no "board" partition in this firmware's table.
bool boardcfg_init(void);
// A namespace in it, as nvs_open: read with nvs_get_*, then nvs_close (after nvs_commit, writing).
esp_err_t boardcfg_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* h);
// A string setting (namespace, key): into out (size n). False: not set.
bool boardcfg_get_str(const char* ns, const char* key, char* out, size_t n);
bool boardcfg_set_str(const char* ns, const char* key, const char* v);  // NULL: removes it
