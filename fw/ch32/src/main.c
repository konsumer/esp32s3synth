// The host board's CH32V203C8T6 firmware: the key matrix and encoders, LINK to the ESP32, MIDI IN/OUT, the USB host
// port (USB-MIDI), the 49 LEDs and sync out. Each part is its own file; the ESP32 flashes this over LINK (fw/esp32).
// The LINK header's spare pins (PB8 PB9 PA2-PA7: I2C, a UART, SPI, the ADC, PWM, GPIO) start as inputs: the ESP32 sets them up
// over LINK (pins.c).
#include "board.h"
#include "debug.h"

int main(void) {
  SystemCoreClockUpdate();
  Delay_Init();
  RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB | RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO |
                             RCC_APB2Periph_USART1,
                         ENABLE);
  RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2 | RCC_APB1Periph_TIM3 | RCC_APB1Periph_USART3, ENABLE);
  RCC_AHBPeriphClockCmd(RCC_AHBPeriph_DMA1, ENABLE);
  RCC_PCLK2Config(RCC_HCLK_Div2);                  // (APB2 at 72MHz: the ADC's clock, 72 / 6, under its 14MHz)
  NVIC_PriorityGroupConfig(NVIC_PriorityGroup_1);  // (1 bit of preemption: LINK above the rest)

  sync_init();
  pins_init();
  leds_init();
  midi_init();
  usbh_init();
  matrix_init();
  link_init();
  for (;;) {
    leds_task();
    usbh_task();
  }
}
