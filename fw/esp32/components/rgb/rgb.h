// The screen board's RGB LED (a WS2812 on IO42), through the RMT. (The host board's 49 LEDs are the CH32V203's:
// link_leds.)
#pragma once

#include <stdbool.h>
#include <stdint.h>

bool rgb_init(void);
void rgb_set(uint8_t r, uint8_t g, uint8_t b);
