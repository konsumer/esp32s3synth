#include "gfx.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "font.h"

static gfx_surface_t* T;  // the target

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

bool gfx_surface_init(gfx_surface_t* s, int w, int h) {
  s->px = calloc((size_t)w * h, sizeof(uint16_t));
  s->w = w;
  s->h = h;
  s->dx0 = 0;
  s->dy0 = 0;
  s->dx1 = w;
  s->dy1 = h;
  return s->px != NULL;
}

void gfx_surface_free(gfx_surface_t* s) {
  free(s->px);
  s->px = NULL;
}

void gfx_target(gfx_surface_t* s) {
  T = s;
}

bool gfx_dirty(gfx_surface_t* s, int* x, int* y, int* w, int* h) {
  if (s->dx0 >= s->dx1 || s->dy0 >= s->dy1) {
    return false;
  }
  *x = s->dx0;
  *y = s->dy0;
  *w = s->dx1 - s->dx0;
  *h = s->dy1 - s->dy0;
  s->dx0 = s->w;
  s->dy0 = s->h;
  s->dx1 = 0;
  s->dy1 = 0;
  return true;
}

// clips x, y, w, h to the target: false if nothing's left. Marks it changed.
static bool clip(int* x, int* y, int* w, int* h) {
  if (*x < 0) {
    *w += *x;
    *x = 0;
  }
  if (*y < 0) {
    *h += *y;
    *y = 0;
  }
  *w = MIN(*w, T->w - *x);
  *h = MIN(*h, T->h - *y);
  if (*w <= 0 || *h <= 0) {
    return false;
  }
  T->dx0 = MIN(T->dx0, *x);
  T->dy0 = MIN(T->dy0, *y);
  T->dx1 = MAX(T->dx1, *x + *w);
  T->dy1 = MAX(T->dy1, *y + *h);
  return true;
}

void gfx_fill_rect(int x, int y, int w, int h, color_t c) {
  if (!clip(&x, &y, &w, &h)) {
    return;
  }
  for (int j = 0; j < h; j++) {
    uint16_t* p = T->px + (y + j) * T->w + x;
    for (int i = 0; i < w; i++) {
      p[i] = c;
    }
  }
}

void gfx_clear(color_t c) {
  gfx_fill_rect(0, 0, T->w, T->h, c);
}

void gfx_pixel(int x, int y, color_t c) {
  if (x >= 0 && y >= 0 && x < T->w && y < T->h) {
    T->px[y * T->w + x] = c;
    T->dx0 = MIN(T->dx0, x);
    T->dy0 = MIN(T->dy0, y);
    T->dx1 = MAX(T->dx1, x + 1);
    T->dy1 = MAX(T->dy1, y + 1);
  }
}

void gfx_hline(int x, int y, int w, color_t c) {
  gfx_fill_rect(x, y, w, 1, c);
}

void gfx_vline(int x, int y, int h, color_t c) {
  gfx_fill_rect(x, y, 1, h, c);
}

void gfx_line(int x0, int y0, int x1, int y1, color_t c) {
  if (y0 == y1) {
    gfx_hline(MIN(x0, x1), y0, abs(x1 - x0) + 1, c);
    return;
  }
  if (x0 == x1) {
    gfx_vline(x0, MIN(y0, y1), abs(y1 - y0) + 1, c);
    return;
  }
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
  for (;;) {
    gfx_pixel(x0, y0, c);
    if (x0 == x1 && y0 == y1) {
      break;
    }
    int e2 = 2 * e;
    if (e2 >= dy) {
      e += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      e += dx;
      y0 += sy;
    }
  }
}

void gfx_rect(int x, int y, int w, int h, color_t c) {
  gfx_hline(x, y, w, c);
  gfx_hline(x, y + h - 1, w, c);
  gfx_vline(x, y, h, c);
  gfx_vline(x + w - 1, y, h, c);
}

// a circle's quarters (Bresenham), spread dx and dy apart: for circles and rounded rectangles
static void arcs(int cx, int cy, int r, int dx, int dy, color_t c, bool fill) {
  int x = r, y = 0, e = 1 - r;
  while (x >= y) {
    if (fill) {
      gfx_hline(cx - x, cy - y, 2 * x + 1 + dx, c);
      gfx_hline(cx - x, cy + y + dy, 2 * x + 1 + dx, c);
      gfx_hline(cx - y, cy - x, 2 * y + 1 + dx, c);
      gfx_hline(cx - y, cy + x + dy, 2 * y + 1 + dx, c);
    } else {
      gfx_pixel(cx + x + dx, cy + y + dy, c);
      gfx_pixel(cx - x, cy + y + dy, c);
      gfx_pixel(cx + x + dx, cy - y, c);
      gfx_pixel(cx - x, cy - y, c);
      gfx_pixel(cx + y + dx, cy + x + dy, c);
      gfx_pixel(cx - y, cy + x + dy, c);
      gfx_pixel(cx + y + dx, cy - x, c);
      gfx_pixel(cx - y, cy - x, c);
    }
    y++;
    if (e < 0) {
      e += 2 * y + 1;
    } else {
      x--;
      e += 2 * (y - x) + 1;
    }
  }
}

void gfx_circle(int cx, int cy, int r, color_t c, bool fill) {
  arcs(cx, cy, r, 0, 0, c, fill);
}

void gfx_round_rect(int x, int y, int w, int h, int r, color_t c, bool fill) {
  r = MIN(r, MIN(w, h) / 2);
  int dx = w - 2 * r - 1, dy = h - 2 * r - 1;
  arcs(x + r, y + r, r, dx, dy, c, fill);
  if (fill) {
    gfx_fill_rect(x, y + r, w, dy + 1, c);
  } else {
    gfx_hline(x + r, y, dx + 1, c);
    gfx_hline(x + r, y + h - 1, dx + 1, c);
    gfx_vline(x, y + r, dy + 1, c);
    gfx_vline(x + w - 1, y + r, dy + 1, c);
  }
}

void gfx_blit(int x, int y, const gfx_surface_t* src, int key) {
  int sx = x < 0 ? -x : 0, sy = y < 0 ? -y : 0, w = src->w, h = src->h;
  if (!clip(&x, &y, &w, &h)) {
    return;
  }
  for (int j = 0; j < h; j++) {
    const uint16_t* s = src->px + (sy + j) * src->w + sx;
    uint16_t* d = T->px + (y + j) * T->w + x;
    for (int i = 0; i < w; i++) {
      if (key < 0 || s[i] != key) {
        d[i] = s[i];
      }
    }
  }
}

int gfx_text(int x, int y, const char* s, int scale, color_t c) {
  for (; *s; s++, x += 6 * scale) {
    uint8_t ch = (uint8_t)*s;
    if (ch < 32 || ch > 126) {
      ch = '?';
    }
    const uint8_t* g = font5x7[ch - 32];
    for (int i = 0; i < 5; i++) {
      for (int j = 0; j < 7; j++) {
        if (g[i] >> j & 1) {
          gfx_fill_rect(x + i * scale, y + j * scale, scale, scale, c);
        }
      }
    }
  }
  return x;
}

int gfx_text_width(const char* s, int scale) {
  int n = 0;
  while (s[n]) {
    n++;
  }
  return n * 6 * scale;
}

int gfx_printf(int x, int y, int scale, color_t c, const char* fmt, ...) {
  char b[128];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof b, fmt, a);
  va_end(a);
  return gfx_text(x, y, b, scale, c);
}
