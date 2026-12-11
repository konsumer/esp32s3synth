// Sync out: pulses on PB2, through 1k to the jack's tip (PB2 is BOOT1 too: its 10k down holds it low at reset), timed
// by the 1ms tick: one pulse, or a clock (BPM x 10, pulses per quarter note), each pulse some ms wide.
#include "board.h"

static volatile int width, high;     // ms
static volatile uint32_t step, acc;  // the clock: acc += step each ms, a pulse each time it passes 60000 * 10 * 1000
static const uint32_t WRAP = 600000000u;

static void out(bool on) {
  GPIO_WriteBit(GPIOB, GPIO_Pin_2, on ? Bit_SET : Bit_RESET);
}

void sync_pulse(int ms) {
  width = ms ? ms : 10;
  high = width;
  out(true);
}

void sync_clock(int bpm10, int ppq, int ms) {
  width = ms ? ms : 10;
  step = (uint32_t)bpm10 * (ppq ? ppq : 2) * 1000u;  // (per ms: bpm10 / 10 * ppq / 60000 of a pulse, scaled)
  acc = WRAP;                                        // (the first pulse now)
}

void sync_stop(void) {
  step = 0;
}

void sync_tick(void) {
  if (step) {
    acc += step;
    if (acc >= WRAP) {
      acc -= WRAP;
      high = width;
      out(true);
    }
  }
  if (high && --high == 0) {
    out(false);
  }
}

void sync_init(void) {
  GPIO_InitTypeDef g = {.GPIO_Pin = GPIO_Pin_2, .GPIO_Speed = GPIO_Speed_10MHz, .GPIO_Mode = GPIO_Mode_Out_PP};
  GPIO_Init(GPIOB, &g);
  out(false);
}
