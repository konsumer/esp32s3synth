// A small graphics library: draw into a surface (RGB565 pixels in memory), then send what changed to the screen.
// Plain C, no dependencies: it knows nothing of the display.
//
//   gfx_surface_t screen;
//   gfx_surface_init(&screen, lcd_width(), lcd_height());
//   gfx_target(&screen);
//   gfx_clear(BLACK);
//   gfx_text(10, 10, "hello", 2, WHITE);
//   int x, y, w, h;
//   if (gfx_dirty(&screen, &x, &y, &w, &h)) lcd_draw(x, y, w, h, screen.px + y * screen.w + x, screen.w);
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef uint16_t color_t;
#define RGB(r, g, b) ((color_t)(((r) & 0xF8) << 8 | ((g) & 0xFC) << 3 | (b) >> 3))
#define BLACK RGB(0, 0, 0)
#define WHITE RGB(255, 255, 255)
#define GRAY RGB(128, 128, 128)
#define DARK RGB(40, 40, 48)
#define RED RGB(255, 60, 60)
#define GREEN RGB(60, 220, 120)
#define BLUE RGB(60, 120, 255)
#define YELLOW RGB(255, 210, 60)
#define ORANGE RGB(255, 150, 40)
#define CYAN RGB(60, 220, 255)

typedef struct {
  uint16_t* px;            // w x h pixels, row by row
  int w, h;                //
  int dx0, dy0, dx1, dy1;  // what changed since gfx_dirty (empty: dx0 >= dx1)
} gfx_surface_t;

// Allocates its pixels (from PSRAM, if there is some: malloc's choice). False: no memory.
bool gfx_surface_init(gfx_surface_t* s, int w, int h);
void gfx_surface_free(gfx_surface_t* s);
// What the drawing functions draw into, from now on.
void gfx_target(gfx_surface_t* s);
// What changed since the last call (and forgets it). False: nothing.
bool gfx_dirty(gfx_surface_t* s, int* x, int* y, int* w, int* h);

void gfx_clear(color_t c);
void gfx_pixel(int x, int y, color_t c);
void gfx_hline(int x, int y, int w, color_t c);
void gfx_vline(int x, int y, int h, color_t c);
void gfx_line(int x0, int y0, int x1, int y1, color_t c);
void gfx_rect(int x, int y, int w, int h, color_t c);
void gfx_fill_rect(int x, int y, int w, int h, color_t c);
void gfx_round_rect(int x, int y, int w, int h, int r, color_t c, bool fill);
void gfx_circle(int cx, int cy, int r, color_t c, bool fill);
// Copies a surface (sprite) in, at x, y. key: a color left out (transparent), or -1 for none.
void gfx_blit(int x, int y, const gfx_surface_t* src, int key);

// Text in a 5x7 font, in 6x8 cells, scaled up by scale (1, 2, ...): ASCII 32-126, the background left as it is.
// Returns the x after it.
int gfx_text(int x, int y, const char* s, int scale, color_t c);
int gfx_text_width(const char* s, int scale);
int gfx_printf(int x, int y, int scale, color_t c, const char* fmt, ...) __attribute__((format(printf, 5, 6)));
