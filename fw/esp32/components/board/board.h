// The pins of the Freenove ESP32-S3 2.8" (FNK0104B) and 4" (FNK0104S) boards (the same on both) and of the
// esp32s3synth host board's cables. hw/README.md has where each comes from.
#pragma once

// the display (SPI): ILI9341 320x240 (2.8") or ST7796 480x320 (4")
#define PIN_LCD_SCK 12
#define PIN_LCD_MOSI 11
#define PIN_LCD_MISO 13
#define PIN_LCD_CS 10
#define PIN_LCD_DC 46
#define PIN_LCD_BL 45  // high: lit

// I2C: the touch panel, the ES8311, and the host board's ES8388 (the screen board has the pull-ups)
#define PIN_I2C_SDA 16
#define PIN_I2C_SCL 15
#define I2C_ADDR_ES8388 0x10
#define I2C_ADDR_ES8311 0x18
#define I2C_ADDR_TOUCH 0x38

// the touch panel (FT6336)
#define PIN_TOUCH_RST 18
#define PIN_TOUCH_INT 17

// the screen board's codec (ES8311: its speaker and mic), the ESP32 its I2S master
#define PIN_ES8311_MCLK 4
#define PIN_ES8311_BCK 5
#define PIN_ES8311_LRCK 7
#define PIN_ES8311_DOUT 8  // to its DAC
#define PIN_ES8311_DIN 6   // from its ADC
#define PIN_AMP_EN 1       // the speaker amp: low, on

// the host board's codec (ES8388: line in, headphone/line out), the I2S master (its own 12.288MHz)
#define PIN_ES8388_BCK 14
#define PIN_ES8388_LRCK 21
#define PIN_ES8388_DOUT 43  // to its DAC (TXD0)
#define PIN_ES8388_DIN 44   // from its ADC (RXD0)

// the host board's CH32V203: LINK (one-wire serial, and its BOOT0) and its reset
#define PIN_LINK 2
#define PIN_CH32_RST 3

// the SD card (4-bit SD_MMC)
#define PIN_SD_CLK 38
#define PIN_SD_CMD 40
#define PIN_SD_D0 39
#define PIN_SD_D1 41
#define PIN_SD_D2 48
#define PIN_SD_D3 47

#define PIN_RGB_LED 42  // the screen board's WS2812
#define PIN_BATTERY 9   // ADC, through a 1:2 divider
#define PIN_BOOT 0      // the BOOT button: low, pressed
