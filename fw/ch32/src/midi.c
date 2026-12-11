// MIDI IN and OUT: USART3 at 31250 (PB10 TX, PB11 RX). What comes in is queued for the ESP32 (and echoed out with
// thru on); what goes out waits in a ring, sent from the TX interrupt.
#include "board.h"

#define N 512  // a power of 2

static uint8_t ring[N];
static volatile uint16_t head, tail;
volatile bool midi_thru;

static int put(uint8_t b) {
  if ((uint16_t)(head - tail) >= N) {
    return 0;
  }
  ring[head % N] = b;
  head++;
  USART_ITConfig(USART3, USART_IT_TXE, ENABLE);
  return 1;
}

int midi_out(const uint8_t* b, int n) {
  int k = 0;
  while (k < n && put(b[k])) {
    k++;
  }
  return k;
}

int midi_room(void) {
  return N - (uint16_t)(head - tail);
}

void USART3_IRQHandler(void) IRQ;
void USART3_IRQHandler(void) {
  if (USART_GetITStatus(USART3, USART_IT_RXNE) != RESET) {
    uint8_t b = (uint8_t)USART_ReceiveData(USART3);
    events_push(LINK_EV_MIDI, b);
    if (midi_thru) {
      put(b);
    }
  }
  if (USART_GetFlagStatus(USART3, USART_FLAG_ORE) != RESET) {
    (void)USART_ReceiveData(USART3);
  }
  if (USART_GetITStatus(USART3, USART_IT_TXE) != RESET) {
    if (tail != head) {
      USART_SendData(USART3, ring[tail % N]);
      tail++;
    } else {
      USART_ITConfig(USART3, USART_IT_TXE, DISABLE);
    }
  }
}

void midi_init(void) {
  GPIO_InitTypeDef g = {.GPIO_Pin = GPIO_Pin_10, .GPIO_Speed = GPIO_Speed_10MHz, .GPIO_Mode = GPIO_Mode_AF_PP};
  GPIO_Init(GPIOB, &g);
  g.GPIO_Pin = GPIO_Pin_11;
  g.GPIO_Mode = GPIO_Mode_IPU;  // (the optocoupler's output: pulled up on the board too)
  GPIO_Init(GPIOB, &g);
  USART_InitTypeDef u = {.USART_BaudRate = 31250, .USART_WordLength = USART_WordLength_8b, .USART_StopBits = USART_StopBits_1, .USART_Parity = USART_Parity_No, .USART_Mode = USART_Mode_Rx | USART_Mode_Tx, .USART_HardwareFlowControl = USART_HardwareFlowControl_None};
  USART_Init(USART3, &u);
  USART_ITConfig(USART3, USART_IT_RXNE, ENABLE);
  NVIC_SetPriority(USART3_IRQn, 0x80);
  NVIC_EnableIRQ(USART3_IRQn);
  USART_Cmd(USART3, ENABLE);
}
