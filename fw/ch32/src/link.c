// LINK: the ESP32's one wire (fw/common/hostproto.h). USART1 at LINK_BAUD: PA10 hears the wire (and its own bytes,
// dropped), PA9 talks through 1k. A frame is taken in in the RX interrupt, and its answer goes out by DMA (DMA1
// channel 4) straight away: the ESP32 waits LINK_TIMEOUT_MS for it.
#include <string.h>

#include "board.h"

static uint8_t rx[LINK_MAX_DATA + 4];
static int rx_n;
static uint32_t rx_at;
static uint8_t tx[LINK_MAX_DATA + 4];
static volatile bool sending;
// POLL's last answer, sent again if it's asked with the same sequence number (its answer was lost)
static uint8_t poll_ans[LINK_MAX_DATA];
static int poll_len = -1;
static uint8_t poll_seq;

static void answer(uint8_t cmd, const uint8_t* d, int n) {
  tx[0] = LINK_ANSWER;
  tx[1] = cmd;
  tx[2] = (uint8_t)n;
  memcpy(tx + 3, d, n);
  uint8_t crc = 0;
  for (int i = 1; i < n + 3; i++) {
    crc = link_crc(crc, tx[i]);
  }
  tx[n + 3] = crc;
  sending = true;
  DMA_Cmd(DMA1_Channel4, DISABLE);
  DMA1_Channel4->MADDR = (uint32_t)tx;
  DMA1_Channel4->CNTR = n + 4;
  USART_ClearFlag(USART1, USART_FLAG_TC);
  DMA_Cmd(DMA1_Channel4, ENABLE);
}

static void handle(uint8_t cmd, const uint8_t* d, int n) {
  uint8_t a[LINK_MAX_DATA];
  int len = 0;
  switch (cmd) {
    case LINK_HELLO:
      a[0] = LINK_ID;
      a[1] = LINK_PROTOCOL;
      a[2] = LINK_FW_VERSION & 0xFF;
      a[3] = LINK_FW_VERSION >> 8;
      len = 4;
      break;
    case LINK_POLL:
      if (n < 1) {
        return;
      }
      if (poll_len < 0 || d[0] != poll_seq) {
        for (int k = 0; k < LINK_KNOBS; k++) {
          poll_ans[k] = (uint8_t)matrix_turns(k);
        }
        poll_len = LINK_KNOBS + 2 * events_pop(poll_ans + LINK_KNOBS, LINK_MAX_EVENTS);
        poll_seq = d[0];
      }
      answer(cmd, poll_ans, poll_len);
      return;
    case LINK_MIDI_OUT:
      midi_out(d, n);
      a[0] = (uint8_t)(midi_room() > 255 ? 255 : midi_room());
      len = 1;
      break;
    case LINK_USB_MIDI_OUT:
      usbh_midi_out(d, n);
      a[0] = (uint8_t)(usbh_room() > 255 ? 255 : usbh_room());
      len = 1;
      break;
    case LINK_LEDS:
      if (n >= 1) {
        leds_set(d[0], d + 1, (n - 1) / 3);
      }
      break;
    case LINK_SYNC:
      if (n >= 2 && d[0] == LINK_SYNC_PULSE) {
        sync_pulse(d[1]);
      } else if (n >= 5 && d[0] == LINK_SYNC_CLOCK) {
        sync_clock(d[1] | d[2] << 8, d[3], d[4]);
      } else {
        sync_stop();
      }
      break;
    case LINK_SET:
      if (n >= 2) {
        if (d[0] == LINK_SET_STEPS) {
          matrix_steps(d[1]);
        } else if (d[0] == LINK_SET_BRIGHTNESS) {
          leds_brightness(d[1]);
        } else if (d[0] == LINK_SET_THRU) {
          midi_thru = d[1] != 0;
        }
      }
      break;
    case LINK_STATE:
      matrix_state(a);
      len = (LINK_SWITCHES + 7) / 8;
      break;
    case LINK_PINS:
      len = pins_info(a);
      break;
    case LINK_PIN_MODE:
      if (n < 2 || !pins_mode(d[0], d[1])) {
        return;  // (not answered: it can't)
      }
      break;
    case LINK_PIN_WRITE:
      if (n >= 2) {
        pins_write(d[0], d[1]);
      }
      break;
    case LINK_PIN_READ:
      a[0] = pins_read();
      len = 1;
      break;
    case LINK_ANALOG_READ:
      len = pins_analog(a);
      break;
    case LINK_I2C_CONFIG:
      pins_i2c_config(n ? d[0] : 0);
      break;
    case LINK_I2C:
      if (n < 2 || d[1] > LINK_I2C_MAX || n - 2 > LINK_I2C_MAX) {
        return;
      }
      a[0] = pins_i2c(d[0], d + 2, n - 2, a + 1, d[1]);
      len = a[0] == LINK_I2C_OK ? 1 + d[1] : 1;
      break;
    case LINK_SPI_CONFIG:
      if (n >= 1 && d[0] == 0xFF) {
        pins_spi_config(0xFF, 0, false);
      } else if (n >= 3) {
        pins_spi_config(d[0] & 3, d[1], d[2] != 0);
      }
      break;
    case LINK_SPI:
      if (n > 128) {
        return;
      }
      pins_spi(d, a, n);
      len = n;
      break;
    case LINK_UART_CONFIG:
      pins_uart_config(n >= 3 ? (uint32_t)(d[0] | d[1] << 8 | d[2] << 16) : 0);
      break;
    case LINK_UART_OUT:
      pins_uart_out(d, n);
      a[0] = (uint8_t)(pins_uart_room() > 255 ? 255 : pins_uart_room());
      len = 1;
      break;
    default:
      return;  // (not answered: the ESP32 sees it's unknown)
  }
  answer(cmd, a, len);
}

// a byte from the wire: a frame's start, its header, data, CRC
static void take(uint8_t b) {
  if (rx_n && millis - rx_at > LINK_TIMEOUT_MS) {
    rx_n = 0;  // (a frame cut short: start again)
  }
  rx_at = millis;
  if (rx_n == 0 && b != LINK_ASK) {
    return;
  }
  rx[rx_n++] = b;
  if (rx_n < 3) {
    return;
  }
  int n = rx[2];
  if (n > LINK_MAX_DATA) {
    rx_n = 0;
    return;
  }
  if (rx_n < n + 4) {
    return;
  }
  rx_n = 0;
  uint8_t crc = 0;
  for (int i = 1; i < n + 3; i++) {
    crc = link_crc(crc, rx[i]);
  }
  if (crc == rx[n + 3]) {
    handle(rx[1], rx + 3, n);
  }
}

void USART1_IRQHandler(void) IRQ;
void USART1_IRQHandler(void) {
  if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET) {
    uint8_t b = (uint8_t)USART_ReceiveData(USART1);
    if (!sending) {
      take(b);
    }
  }
  if (USART_GetFlagStatus(USART1, USART_FLAG_ORE) != RESET) {
    (void)USART_ReceiveData(USART1);  // (an overrun: cleared by reading)
  }
  if (USART_GetITStatus(USART1, USART_IT_TC) != RESET) {
    USART_ClearITPendingBit(USART1, USART_IT_TC);
    if (sending && !DMA1_Channel4->CNTR) {
      sending = false;  // (its last byte's echo came in before this: dropped)
    }
  }
}

void link_init(void) {
  GPIO_InitTypeDef g = {.GPIO_Pin = GPIO_Pin_9, .GPIO_Speed = GPIO_Speed_50MHz, .GPIO_Mode = GPIO_Mode_AF_PP};
  GPIO_Init(GPIOA, &g);
  g.GPIO_Pin = GPIO_Pin_10;
  g.GPIO_Mode = GPIO_Mode_IPU;
  GPIO_Init(GPIOA, &g);
  USART_InitTypeDef u = {.USART_BaudRate = LINK_BAUD, .USART_WordLength = USART_WordLength_8b, .USART_StopBits = USART_StopBits_1, .USART_Parity = USART_Parity_No, .USART_Mode = USART_Mode_Rx | USART_Mode_Tx, .USART_HardwareFlowControl = USART_HardwareFlowControl_None};
  USART_Init(USART1, &u);
  DMA_InitTypeDef d = {.DMA_PeripheralBaseAddr = (uint32_t)&USART1->DATAR, .DMA_MemoryBaseAddr = (uint32_t)tx, .DMA_DIR = DMA_DIR_PeripheralDST, .DMA_BufferSize = 1, .DMA_PeripheralInc = DMA_PeripheralInc_Disable, .DMA_MemoryInc = DMA_MemoryInc_Enable, .DMA_PeripheralDataSize = DMA_PeripheralDataSize_Byte, .DMA_MemoryDataSize = DMA_MemoryDataSize_Byte, .DMA_Mode = DMA_Mode_Normal, .DMA_Priority = DMA_Priority_High, .DMA_M2M = DMA_M2M_Disable};
  DMA_Init(DMA1_Channel4, &d);
  USART_DMACmd(USART1, USART_DMAReq_Tx, ENABLE);
  USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
  USART_ITConfig(USART1, USART_IT_TC, ENABLE);
  NVIC_SetPriority(USART1_IRQn, 0x00);  // (first: it can interrupt the scan, which takes longer than a byte)
  NVIC_EnableIRQ(USART1_IRQn);
  USART_Cmd(USART1, ENABLE);
}
