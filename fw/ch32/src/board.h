// The host board's CH32V203C8T6: what's on its pins (hw/README.md: "CH32V203C8T6 (U1)"), and what's shared.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ch32v20x.h"
#include "hostproto.h"

#define IRQ __attribute__((interrupt("WCH-Interrupt-fast")))

// events for the ESP32 (LINK_EV_*: a kind, then a byte), queued from anywhere: taken by LINK_POLL
void events_push(uint8_t kind, uint8_t b);
int events_pop(uint8_t* out, int max);  // up to max events (2 bytes each) into out: how many

// the 1kHz tick (matrix.c's timer): milliseconds since the start
extern volatile uint32_t millis;

// matrix.c
void matrix_init(void);
void matrix_steps(int steps);   // encoder quarter cycles a detent
int8_t matrix_turns(int knob);  // detents since asked (and forgets them)
void matrix_state(uint8_t bits[(LINK_SWITCHES + 7) / 8]);

// link.c
void link_init(void);

// midi.c: MIDI IN and OUT (USART3)
void midi_init(void);
int midi_out(const uint8_t* b, int n);  // queues them: how many fit
int midi_room(void);
extern volatile bool midi_thru;

// leds.c
void leds_init(void);
void leds_set(int first, const uint8_t* rgb, int n);
void leds_brightness(uint8_t max);
void leds_task(void);  // sends them if they changed (from the main loop)

// sync.c (called from the tick)
void sync_pulse(int ms);
void sync_clock(int bpm10, int ppq, int ms);
void sync_stop(void);
void sync_tick(void);
void sync_init(void);

// pins.c: the spare pins (the LINK header), driven from the ESP32
void pins_init(void);
bool pins_mode(int pin, int mode);
void pins_write(int pin, uint8_t v);
uint8_t pins_read(void);
int pins_info(uint8_t* out);    // LINK_PINS' answer: its length
int pins_analog(uint8_t* out);  // LINK_ANALOG_READ's answer: its length
void pins_tick(void);
void pins_i2c_config(int speed);
uint8_t pins_i2c(uint8_t addr, const uint8_t* w, int nw, uint8_t* r, int nr);
void pins_spi_config(int mode, int clock, bool cs);
void pins_spi(const uint8_t* w, uint8_t* r, int n);
void pins_uart_config(uint32_t baud);
int pins_uart_out(const uint8_t* b, int n);
int pins_uart_room(void);

// usbh.c: the USB host port (USB-MIDI devices)
void usbh_init(void);
void usbh_task(void);  // from the main loop
int usbh_midi_out(const uint8_t* b, int n);
int usbh_room(void);
