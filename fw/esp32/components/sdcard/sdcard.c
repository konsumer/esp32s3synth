#include "sdcard.h"

#include "board.h"
#include "driver/sdmmc_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

static sdmmc_card_t* card;

bool sdcard_mount(void) {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.width = 4;
  slot.clk = PIN_SD_CLK;
  slot.cmd = PIN_SD_CMD;
  slot.d0 = PIN_SD_D0;
  slot.d1 = PIN_SD_D1;
  slot.d2 = PIN_SD_D2;
  slot.d3 = PIN_SD_D3;
  slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
  esp_vfs_fat_sdmmc_mount_config_t m = {.max_files = 4, .allocation_unit_size = 16 * 1024};
  return esp_vfs_fat_sdmmc_mount(SDCARD_ROOT, &host, &slot, &m, &card) == ESP_OK;
}

void sdcard_unmount(void) {
  if (card) {
    esp_vfs_fat_sdcard_unmount(SDCARD_ROOT, card);
    card = NULL;
  }
}

uint32_t sdcard_mb(void) {
  return card ? (uint32_t)((uint64_t)card->csd.capacity * card->csd.sector_size / (1024 * 1024)) : 0;
}
