// The 49 SK6812MINI-Es (one chain, GRB, WS2812 timing) on PB5: TIM3's channel 2 (partly remapped to PB5) makes each
// bit a 1.25us PWM period, 0.33us high for a 0 and 0.67us for a 1, its compare value fed by DMA (DMA1 channel 3, on
// TIM3's update). Then the line stays low: the next frame comes 80us or more later (the reset).
#include <string.h>

#include "board.h"

#define PERIOD 180  // 1.25us at 144MHz
#define T0 48       // 0.33us
#define T1 96       // 0.67us
#define BITS (LINK_LEDS_N * 24)

static uint8_t rgb[LINK_LEDS_N][3];
static uint8_t bits[BITS + 1];  // compare values, then a 0 (low) to end on
static volatile bool changed = true;
static uint8_t limit = 64;  // (49 LEDs at full white: about 3A. Limited to a quarter unless asked)
static uint32_t last;

void leds_set(int first, const uint8_t* c, int n) {
  for (int i = 0; i < n && first + i < LINK_LEDS_N; i++) {
    if (first + i >= 0) {
      memcpy(rgb[first + i], c + 3 * i, 3);
    }
  }
  changed = true;
}

void leds_brightness(uint8_t max) {
  limit = max;
  changed = true;
}

void leds_task(void) {
  if (!changed || DMA_GetCurrDataCounter(DMA1_Channel3) || millis - last < 2) {
    return;  // (nothing new, still sending, or the reset time not over)
  }
  changed = false;
  uint8_t* b = bits;
  for (int i = 0; i < LINK_LEDS_N; i++) {
    uint8_t grb[3] = {rgb[i][1], rgb[i][0], rgb[i][2]};
    for (int c = 0; c < 3; c++) {
      uint8_t v = (uint8_t)(grb[c] * (limit + 1) >> 8);
      for (int k = 7; k >= 0; k--) {
        *b++ = v >> k & 1 ? T1 : T0;
      }
    }
  }
  *b = 0;
  DMA_Cmd(DMA1_Channel3, DISABLE);
  DMA1_Channel3->MADDR = (uint32_t)bits;
  DMA1_Channel3->CNTR = BITS + 1;
  DMA_Cmd(DMA1_Channel3, ENABLE);
  last = millis;
}

void leds_init(void) {
  GPIO_PinRemapConfig(GPIO_PartialRemap_TIM3, ENABLE);
  GPIO_InitTypeDef g = {.GPIO_Pin = GPIO_Pin_5, .GPIO_Speed = GPIO_Speed_50MHz, .GPIO_Mode = GPIO_Mode_AF_PP};
  GPIO_Init(GPIOB, &g);
  TIM_TimeBaseInitTypeDef t = {.TIM_Prescaler = 0, .TIM_Period = PERIOD - 1, .TIM_CounterMode = TIM_CounterMode_Up};
  TIM_TimeBaseInit(TIM3, &t);
  TIM_OCInitTypeDef o = {.TIM_OCMode = TIM_OCMode_PWM1, .TIM_OutputState = TIM_OutputState_Enable, .TIM_Pulse = 0, .TIM_OCPolarity = TIM_OCPolarity_High};
  TIM_OC2Init(TIM3, &o);
  TIM_OC2PreloadConfig(TIM3, TIM_OCPreload_Enable);  // (each value takes effect at the next period)
  DMA_InitTypeDef d = {.DMA_PeripheralBaseAddr = (uint32_t)&TIM3->CH2CVR, .DMA_MemoryBaseAddr = (uint32_t)bits, .DMA_DIR = DMA_DIR_PeripheralDST, .DMA_BufferSize = 0, .DMA_PeripheralInc = DMA_PeripheralInc_Disable, .DMA_MemoryInc = DMA_MemoryInc_Enable, .DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord, .DMA_MemoryDataSize = DMA_MemoryDataSize_Byte, .DMA_Mode = DMA_Mode_Normal, .DMA_Priority = DMA_Priority_VeryHigh, .DMA_M2M = DMA_M2M_Disable};
  DMA_Init(DMA1_Channel3, &d);
  TIM_DMACmd(TIM3, TIM_DMA_Update, ENABLE);
  TIM_Cmd(TIM3, ENABLE);
  memset(rgb, 0, sizeof rgb);
  changed = true;
}
