// The spare pins (the LINK header, J11), Firmata-style: the ESP32 decides what each one is over LINK, so a firmware can add switches,
// LEDs, a CV out, sensors and the like without a new CH32V203 firmware.
//
//   PB8, PB9   GPIO; PWM (TIM4 channels 3, 4: 8-bit at 562kHz, smooth through an RC filter); I2C1 (remapped: SCL,
//              SDA); 5V tolerant
//   PA2, PA3   GPIO; PWM (TIM2 channels 3, 4: the tick's timer, 1kHz with 1000 steps); USART2 (TX, RX); ADC 2, 3
//   PA4-PA7    GPIO; SPI1 (NSS, SCK, MISO, MOSI); ADC 4-7
//
// I2C and SPI transfers run in LINK's interrupt, while the ESP32 waits for the answer: keep them short (the matrix
// scan waits for them too).
#include <string.h>

#include "board.h"

typedef struct {
  GPIO_TypeDef* port;
  uint16_t pin;
  char name;
  uint8_t num, can;
} spare_t;

#define IO (LINK_CAN_INPUT | LINK_CAN_OUTPUT)
static const spare_t PINS[LINK_SPARE_PINS] = {
    {GPIOB, GPIO_Pin_8, 'B', 8, IO | LINK_CAN_PWM | LINK_CAN_I2C | LINK_CAN_5V},
    {GPIOB, GPIO_Pin_9, 'B', 9, IO | LINK_CAN_PWM | LINK_CAN_I2C | LINK_CAN_5V},
    {GPIOA, GPIO_Pin_2, 'A', 2, IO | LINK_CAN_PWM | LINK_CAN_UART | LINK_CAN_ADC},
    {GPIOA, GPIO_Pin_3, 'A', 3, IO | LINK_CAN_PWM | LINK_CAN_UART | LINK_CAN_ADC},
    {GPIOA, GPIO_Pin_4, 'A', 4, IO | LINK_CAN_SPI | LINK_CAN_ADC},
    {GPIOA, GPIO_Pin_5, 'A', 5, IO | LINK_CAN_SPI | LINK_CAN_ADC},
    {GPIOA, GPIO_Pin_6, 'A', 6, IO | LINK_CAN_SPI | LINK_CAN_ADC},
    {GPIOA, GPIO_Pin_7, 'A', 7, IO | LINK_CAN_SPI | LINK_CAN_ADC},
};

#define TAKEN 0xFE  // (a mode: the pin belongs to I2C, SPI or the UART)

static uint8_t mode[LINK_SPARE_PINS];
static uint8_t inputs;  // pins that are inputs (bit pin)
static uint8_t last;    // their levels at the last tick
static bool adc_on, spi_cs;

static void pin_init(int p, GPIOMode_TypeDef m) {
  GPIO_InitTypeDef g = {.GPIO_Pin = PINS[p].pin, .GPIO_Speed = GPIO_Speed_50MHz, .GPIO_Mode = m};
  GPIO_Init(PINS[p].port, &g);
}

static void take(int p, GPIOMode_TypeDef m) {
  pin_init(p, m);
  mode[p] = TAKEN;
  inputs &= ~(1 << p);
}

// ------------------------------------------------------------------------------------------------- PWM ---

static void pwm_start(int p) {
  TIM_OCInitTypeDef o = {.TIM_OCMode = TIM_OCMode_PWM1, .TIM_OutputState = TIM_OutputState_Enable, .TIM_Pulse = 0, .TIM_OCPolarity = TIM_OCPolarity_High};
  if (p <= LINK_PIN_PB9) {
    static bool started;
    if (!started) {
      TIM_TimeBaseInitTypeDef t = {.TIM_Prescaler = 0, .TIM_Period = 255, .TIM_CounterMode = TIM_CounterMode_Up};
      RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM4, ENABLE);
      TIM_TimeBaseInit(TIM4, &t);
      TIM_Cmd(TIM4, ENABLE);
      started = true;
    }
    if (p == LINK_PIN_PB8) {
      TIM_OC3Init(TIM4, &o);
      TIM_OC3PreloadConfig(TIM4, TIM_OCPreload_Enable);
    } else {
      TIM_OC4Init(TIM4, &o);
      TIM_OC4PreloadConfig(TIM4, TIM_OCPreload_Enable);
    }
  } else if (p == LINK_PIN_PA2) {  // TIM2 is the tick's (1MHz, 1000 a period): only a channel is added
    TIM_OC3Init(TIM2, &o);
    TIM_OC3PreloadConfig(TIM2, TIM_OCPreload_Enable);
  } else {
    TIM_OC4Init(TIM2, &o);
    TIM_OC4PreloadConfig(TIM2, TIM_OCPreload_Enable);
  }
}

static void pwm_set(int p, uint8_t v) {
  uint16_t fast = v == 255 ? 256 : v, slow = (uint16_t)(v * 1000 / 255);  // (256: always high)
  switch (p) {
    case LINK_PIN_PB8:
      TIM_SetCompare3(TIM4, fast);
      break;
    case LINK_PIN_PB9:
      TIM_SetCompare4(TIM4, fast);
      break;
    case LINK_PIN_PA2:
      TIM_SetCompare3(TIM2, slow);
      break;
    case LINK_PIN_PA3:
      TIM_SetCompare4(TIM2, slow);
      break;
  }
}

// ------------------------------------------------------------------------------------------------- ADC ---

static void adc_start(void) {
  if (adc_on) {
    return;
  }
  RCC_ADCCLKConfig(RCC_PCLK2_Div6);  // (72MHz / 6: 12MHz, under its 14MHz)
  RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);
  ADC_InitTypeDef a = {.ADC_Mode = ADC_Mode_Independent, .ADC_ScanConvMode = DISABLE, .ADC_ContinuousConvMode = DISABLE, .ADC_ExternalTrigConv = ADC_ExternalTrigConv_None, .ADC_DataAlign = ADC_DataAlign_Right, .ADC_NbrOfChannel = 1};
  ADC_Init(ADC1, &a);
  ADC_Cmd(ADC1, ENABLE);
  ADC_ResetCalibration(ADC1);
  while (ADC_GetResetCalibrationStatus(ADC1)) {
  }
  ADC_StartCalibration(ADC1);
  while (ADC_GetCalibrationStatus(ADC1)) {
  }
  adc_on = true;
}

static uint16_t adc_read(int channel) {
  ADC_RegularChannelConfig(ADC1, (uint8_t)channel, 1, ADC_SampleTime_55Cycles5);
  ADC_SoftwareStartConvCmd(ADC1, ENABLE);
  for (int i = 0; i < 10000 && !ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC); i++) {
  }
  return ADC_GetConversionValue(ADC1);
}

int pins_analog(uint8_t* out) {
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    uint16_t v = mode[p] == LINK_MODE_ANALOG ? adc_read(PINS[p].num) : 0;  // (PA2-PA7: channels 2-7)
    out[2 * p] = (uint8_t)v;
    out[2 * p + 1] = (uint8_t)(v >> 8);
  }
  return 2 * LINK_SPARE_PINS;
}

// ------------------------------------------------------------------------------------------- GPIO modes ---

bool pins_mode(int p, int m) {
  if (p < 0 || p >= LINK_SPARE_PINS || m > LINK_MODE_ANALOG ||
      (m == LINK_MODE_PWM && !(PINS[p].can & LINK_CAN_PWM)) ||
      (m == LINK_MODE_ANALOG && !(PINS[p].can & LINK_CAN_ADC))) {
    return false;
  }
  static const GPIOMode_TypeDef MODES[] = {GPIO_Mode_IN_FLOATING, GPIO_Mode_IPU, GPIO_Mode_IPD, GPIO_Mode_Out_PP,
                                           GPIO_Mode_Out_OD, GPIO_Mode_AF_PP, GPIO_Mode_AIN};
  if (m == LINK_MODE_OUTPUT || m == LINK_MODE_OUTPUT_OD) {
    GPIO_ResetBits(PINS[p].port, PINS[p].pin);  // (starts low)
  }
  if (m == LINK_MODE_PWM && mode[p] != LINK_MODE_PWM) {
    pwm_start(p);
    pwm_set(p, 0);
  }
  if (m == LINK_MODE_ANALOG) {
    adc_start();
  }
  pin_init(p, MODES[m]);
  mode[p] = (uint8_t)m;
  if (m <= LINK_MODE_INPUT_PULLDOWN) {
    inputs |= 1 << p;
  } else {
    inputs &= ~(1 << p);
  }
  return true;
}

void pins_write(int p, uint8_t v) {
  if (p < 0 || p >= LINK_SPARE_PINS || mode[p] == TAKEN) {
    return;
  }
  if (mode[p] == LINK_MODE_PWM) {
    pwm_set(p, v);
  } else {
    GPIO_WriteBit(PINS[p].port, PINS[p].pin, v ? Bit_SET : Bit_RESET);
  }
}

uint8_t pins_read(void) {
  uint8_t b = 0;
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    b |= (uint8_t)(GPIO_ReadInputDataBit(PINS[p].port, PINS[p].pin) << p);
  }
  return b;
}

int pins_info(uint8_t* out) {
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    out[3 * p] = (uint8_t)PINS[p].name;
    out[3 * p + 1] = PINS[p].num;
    out[3 * p + 2] = PINS[p].can;
  }
  return 3 * LINK_SPARE_PINS;
}

void pins_tick(void) {
  if (!inputs) {
    return;
  }
  uint8_t now = pins_read() & inputs, changed = (now ^ last) & inputs;
  last = now;
  for (int p = 0; changed; p++, changed >>= 1) {
    if (changed & 1) {
      events_push(LINK_EV_PIN, (uint8_t)(p | (now >> p & 1) << 7));
    }
  }
}

// ------------------------------------------------------------------------------------------------- I2C ---

static bool i2c_on;

void pins_i2c_config(int speed) {
  if (!speed) {
    if (i2c_on) {
      I2C_Cmd(I2C1, DISABLE);
      i2c_on = false;
    }
    pins_mode(LINK_PIN_PB8, LINK_MODE_INPUT);
    pins_mode(LINK_PIN_PB9, LINK_MODE_INPUT);
    return;
  }
  RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);
  GPIO_PinRemapConfig(GPIO_Remap_I2C1, ENABLE);
  take(LINK_PIN_PB8, GPIO_Mode_AF_OD);
  take(LINK_PIN_PB9, GPIO_Mode_AF_OD);
  I2C_DeInit(I2C1);
  I2C_InitTypeDef i = {.I2C_ClockSpeed = (uint32_t)(speed > 4 ? 4 : speed) * 100000, .I2C_Mode = I2C_Mode_I2C, .I2C_DutyCycle = I2C_DutyCycle_2, .I2C_OwnAddress1 = 0, .I2C_Ack = I2C_Ack_Enable, .I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit};
  I2C_Init(I2C1, &i);
  I2C_Cmd(I2C1, ENABLE);
  i2c_on = true;
}

// waits for an event: false if it timed out, or (*nack) a NACK came instead
static bool wait(uint32_t ev, bool* nack) {
  for (int i = 0; i < 40000; i++) {  // (about 2ms)
    if (I2C_CheckEvent(I2C1, ev)) {
      return true;
    }
    if (I2C_GetFlagStatus(I2C1, I2C_FLAG_AF)) {
      I2C_ClearFlag(I2C1, I2C_FLAG_AF);
      *nack = true;
      return false;
    }
  }
  return false;
}

static uint8_t fail(bool nack, uint8_t why) {
  I2C_GenerateSTOP(I2C1, ENABLE);
  I2C_AcknowledgeConfig(I2C1, ENABLE);
  return nack ? why : LINK_I2C_TIMEOUT;
}

// writes w (nw bytes), then reads nr into r, at addr: LINK_I2C_*
uint8_t pins_i2c(uint8_t addr, const uint8_t* w, int nw, uint8_t* r, int nr) {
  bool nack = false;
  if (!i2c_on) {
    return LINK_I2C_TIMEOUT;
  }
  if (nw || !nr) {
    I2C_GenerateSTART(I2C1, ENABLE);
    if (!wait(I2C_EVENT_MASTER_MODE_SELECT, &nack)) {
      return fail(nack, LINK_I2C_NACK);
    }
    I2C_Send7bitAddress(I2C1, (uint8_t)(addr << 1), I2C_Direction_Transmitter);
    if (!wait(I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED, &nack)) {
      return fail(nack, LINK_I2C_NACK);
    }
    for (int i = 0; i < nw; i++) {
      I2C_SendData(I2C1, w[i]);
      if (!wait(I2C_EVENT_MASTER_BYTE_TRANSMITTED, &nack)) {
        return fail(nack, LINK_I2C_DATA_NACK);
      }
    }
  }
  if (nr) {  // (a repeated start, if it wrote first)
    I2C_GenerateSTART(I2C1, ENABLE);
    if (!wait(I2C_EVENT_MASTER_MODE_SELECT, &nack)) {
      return fail(nack, LINK_I2C_NACK);
    }
    I2C_AcknowledgeConfig(I2C1, nr > 1 ? ENABLE : DISABLE);  // (one byte: NACKed, set before its address is acked)
    I2C_Send7bitAddress(I2C1, (uint8_t)(addr << 1), I2C_Direction_Receiver);
    if (!wait(I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED, &nack)) {
      return fail(nack, LINK_I2C_NACK);
    }
    for (int i = 0; i < nr; i++) {
      if (i == nr - 1) {
        I2C_AcknowledgeConfig(I2C1, DISABLE);
        I2C_GenerateSTOP(I2C1, ENABLE);
      }
      if (!wait(I2C_EVENT_MASTER_BYTE_RECEIVED, &nack)) {
        return fail(nack, LINK_I2C_DATA_NACK);
      }
      r[i] = I2C_ReceiveData(I2C1);
    }
    I2C_AcknowledgeConfig(I2C1, ENABLE);
  } else {
    I2C_GenerateSTOP(I2C1, ENABLE);
  }
  return LINK_I2C_OK;
}

// ------------------------------------------------------------------------------------------------- SPI ---

void pins_spi_config(int spi_mode, int clock, bool cs) {
  if (spi_mode == 0xFF) {
    SPI_Cmd(SPI1, DISABLE);
    for (int p = LINK_PIN_PA4; p <= LINK_PIN_PA7; p++) {
      pins_mode(p, LINK_MODE_INPUT);
    }
    return;
  }
  RCC_APB2PeriphClockCmd(RCC_APB2Periph_SPI1, ENABLE);
  take(LINK_PIN_PA5, GPIO_Mode_AF_PP);
  take(LINK_PIN_PA6, GPIO_Mode_IN_FLOATING);
  take(LINK_PIN_PA7, GPIO_Mode_AF_PP);
  spi_cs = cs;
  if (cs) {
    GPIO_SetBits(GPIOA, GPIO_Pin_4);  // (high: not selected)
    take(LINK_PIN_PA4, GPIO_Mode_Out_PP);
  }
  SPI_InitTypeDef s = {.SPI_Direction = SPI_Direction_2Lines_FullDuplex, .SPI_Mode = SPI_Mode_Master, .SPI_DataSize = SPI_DataSize_8b, .SPI_CPOL = spi_mode & 2 ? SPI_CPOL_High : SPI_CPOL_Low, .SPI_CPHA = spi_mode & 1 ? SPI_CPHA_2Edge : SPI_CPHA_1Edge, .SPI_NSS = SPI_NSS_Soft, .SPI_BaudRatePrescaler = (uint16_t)((clock > 7 ? 7 : clock) << 3), .SPI_FirstBit = SPI_FirstBit_MSB, .SPI_CRCPolynomial = 7};
  SPI_Init(SPI1, &s);
  SPI_Cmd(SPI1, ENABLE);
}

void pins_spi(const uint8_t* w, uint8_t* r, int n) {
  if (spi_cs) {
    GPIO_ResetBits(GPIOA, GPIO_Pin_4);
  }
  for (int i = 0; i < n; i++) {
    int t = 0;
    while (!SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) && t++ < 100000) {
    }
    SPI_I2S_SendData(SPI1, w[i]);
    t = 0;
    while (!SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_RXNE) && t++ < 100000) {
    }
    r[i] = (uint8_t)SPI_I2S_ReceiveData(SPI1);
  }
  if (spi_cs) {
    while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_BSY)) {
    }
    GPIO_SetBits(GPIOA, GPIO_Pin_4);
  }
}

// ------------------------------------------------------------------------------------------------ UART ---

#define UN 256  // bytes waiting to go out (a power of 2)
static uint8_t uring[UN];
static volatile uint16_t uhead, utail;

void pins_uart_config(uint32_t baud) {
  if (!baud) {
    USART_Cmd(USART2, DISABLE);
    NVIC_DisableIRQ(USART2_IRQn);
    pins_mode(LINK_PIN_PA2, LINK_MODE_INPUT);
    pins_mode(LINK_PIN_PA3, LINK_MODE_INPUT);
    return;
  }
  RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);
  take(LINK_PIN_PA2, GPIO_Mode_AF_PP);
  take(LINK_PIN_PA3, GPIO_Mode_IPU);
  USART_InitTypeDef u = {.USART_BaudRate = baud, .USART_WordLength = USART_WordLength_8b, .USART_StopBits = USART_StopBits_1, .USART_Parity = USART_Parity_No, .USART_Mode = USART_Mode_Rx | USART_Mode_Tx, .USART_HardwareFlowControl = USART_HardwareFlowControl_None};
  USART_Init(USART2, &u);
  USART_ITConfig(USART2, USART_IT_RXNE, ENABLE);
  NVIC_SetPriority(USART2_IRQn, 0x80);
  NVIC_EnableIRQ(USART2_IRQn);
  USART_Cmd(USART2, ENABLE);
}

int pins_uart_out(const uint8_t* b, int n) {
  int k = 0;
  while (k < n && (uint16_t)(uhead - utail) < UN) {
    uring[uhead % UN] = b[k++];
    uhead++;
  }
  USART_ITConfig(USART2, USART_IT_TXE, ENABLE);
  return k;
}

int pins_uart_room(void) {
  return UN - (uint16_t)(uhead - utail);
}

void USART2_IRQHandler(void) IRQ;
void USART2_IRQHandler(void) {
  if (USART_GetITStatus(USART2, USART_IT_RXNE) != RESET) {
    events_push(LINK_EV_UART, (uint8_t)USART_ReceiveData(USART2));
  }
  if (USART_GetFlagStatus(USART2, USART_FLAG_ORE) != RESET) {
    (void)USART_ReceiveData(USART2);
  }
  if (USART_GetITStatus(USART2, USART_IT_TXE) != RESET) {
    if (utail != uhead) {
      USART_SendData(USART2, uring[utail % UN]);
      utail++;
    } else {
      USART_ITConfig(USART2, USART_IT_TXE, DISABLE);
    }
  }
}

void pins_init(void) {
  for (int p = 0; p < LINK_SPARE_PINS; p++) {
    pins_mode(p, LINK_MODE_INPUT);
  }
  last = pins_read() & inputs;
}
