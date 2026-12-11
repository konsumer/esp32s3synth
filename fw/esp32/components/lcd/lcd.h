// The screen board's display, landscape: ILI9341 320x240 (2.8") or ST7796 480x320 (4"), found by its ID.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { LCD_NONE,
               LCD_ILI9341,
               LCD_ST7796 } lcd_type_t;

// Starts it (dark: lcd_backlight to light it). flip: turned 180 degrees. Which controller it found.
lcd_type_t lcd_init(bool flip);
int lcd_width(void);
int lcd_height(void);
void lcd_backlight(bool on);

// Draws w x h pixels (RGB565, in the CPU's byte order) at x, y. stride: pixels from one row's start to the next's.
// Returns when it's sent (px can be reused).
void lcd_draw(int x, int y, int w, int h, const uint16_t* px, int stride);
