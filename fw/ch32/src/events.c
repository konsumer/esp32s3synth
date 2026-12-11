// The events waiting for the ESP32's next LINK_POLL: a ring, pushed from interrupts and the main loop, taken from
// LINK's interrupt. Interrupts are all one priority (they don't nest), so only the main loop needs to hold them off.
#include "board.h"

#define N 256  // events (a power of 2)

static uint8_t ring[N][2];
static volatile uint16_t head, tail;

void events_push(uint8_t kind, uint8_t b) {
  uint32_t m = __get_MSTATUS();
  __disable_irq();
  if ((uint16_t)(head - tail) < N) {
    ring[head % N][0] = kind;
    ring[head % N][1] = b;
    head++;
  }
  __set_MSTATUS(m);
}

int events_pop(uint8_t* out, int max) {
  int n = 0;
  while (n < max && tail != head) {
    out[2 * n] = ring[tail % N][0];
    out[2 * n + 1] = ring[tail % N][1];
    tail++;
    n++;
  }
  return n;
}
