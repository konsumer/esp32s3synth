#include "boardcfg.h"

#include "esp_log.h"
#include "nvs_flash.h"

static const char* TAG = "boardcfg";
static bool ready;

bool boardcfg_init(void) {
  esp_err_t e = nvs_flash_init_partition(BOARDCFG_PARTITION);
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_LOGW(TAG, "the board's settings were unreadable: starting them again");
    nvs_flash_erase_partition(BOARDCFG_PARTITION);
    e = nvs_flash_init_partition(BOARDCFG_PARTITION);
  }
  ready = e == ESP_OK;
  if (!ready) {
    ESP_LOGW(TAG, "no \"%s\" partition (partitions.csv): the board's settings won't be kept", BOARDCFG_PARTITION);
  }
  return ready;
}

esp_err_t boardcfg_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* h) {
  return ready ? nvs_open_from_partition(BOARDCFG_PARTITION, ns, mode, h) : ESP_ERR_NVS_NOT_INITIALIZED;
}

bool boardcfg_get_str(const char* ns, const char* key, char* out, size_t n) {
  nvs_handle_t h;
  if (boardcfg_open(ns, NVS_READONLY, &h) != ESP_OK) {
    return false;
  }
  bool ok = nvs_get_str(h, key, out, &n) == ESP_OK;
  nvs_close(h);
  return ok;
}

bool boardcfg_set_str(const char* ns, const char* key, const char* v) {
  nvs_handle_t h;
  if (boardcfg_open(ns, NVS_READWRITE, &h) != ESP_OK) {
    return false;
  }
  bool ok = (v ? nvs_set_str(h, key, v) : nvs_erase_key(h, key)) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}
