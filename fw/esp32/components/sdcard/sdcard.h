// The screen board's SD card (4-bit SD_MMC), as a FAT filesystem at SDCARD_ROOT: then plain fopen("/sd/...").
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SDCARD_ROOT "/sd"

bool sdcard_mount(void);
void sdcard_unmount(void);
// The card's size in MB (0: none mounted).
uint32_t sdcard_mb(void);
