// LINK: the protocol between the ESP32 and the host board's CH32V203, shared by both firmwares (fw/esp32, fw/ch32).
// hw/README.md ("LINK: the ESP32 and the CH32V203") has the details.
//
// One wire, UART 8N1, idle high: the ESP32's IO2 (TX open drain, and RX) and the CH32V203's USART1 (PA9 TX through
// 1k, PA10 RX). Each end hears its own bytes and drops them. The ESP32 asks, the CH32V203 answers within 1ms.
//
// A frame: LINK_ASK or LINK_ANSWER, the command, the data's length (0-LINK_MAX_DATA), the data, then a CRC-8
// (polynomial 0x07, start 0) of the command, length and data. An answer has the command it answers.
#pragma once

#include <stdint.h>

#define LINK_BAUD 1000000
#define LINK_ASK 0xA5
#define LINK_ANSWER 0x5A
#define LINK_MAX_DATA 250
#define LINK_TIMEOUT_MS 2

#define LINK_ID 0x53
#define LINK_PROTOCOL 1
#define LINK_FW_VERSION 1  // the CH32V203 firmware's: the ESP32 flashes its own if HELLO's differs

// commands: what's asked with, what's answered
#define LINK_HELLO 0x01         // -: LINK_ID, LINK_PROTOCOL, the firmware's version (2 bytes, little-endian)
#define LINK_POLL 0x02          // a sequence number: 8 knob turns (int8), then up to LINK_MAX_EVENTS events (2 bytes)
#define LINK_MIDI_OUT 0x03      // bytes for MIDI OUT: room left (bytes)
#define LINK_USB_MIDI_OUT 0x04  // MIDI bytes for the USB device: room left
#define LINK_LEDS 0x05          // the first LED's number, then R G B for each from it: -
#define LINK_SYNC 0x06          // LINK_SYNC_*: -
#define LINK_SET 0x07           // a LINK_SET_* setting, its value: -
#define LINK_STATE 0x08         // -: LINK_SWITCHES bits, the switches down now (id's bit id % 8 of byte id / 8)
// the spare pins (the LINK header, J11), Firmata-style: set up and used from the ESP32, so the CH32V203's firmware needn't change
#define LINK_PINS 0x09         // -: for each spare pin: its port ('A'-'D'), its number, what it can do (LINK_CAN_*)
#define LINK_PIN_MODE 0x0A     // a pin (LINK_PIN_*), a LINK_MODE_*: - (or nothing answered: it can't)
#define LINK_PIN_WRITE 0x0B    // a pin, its level (0/1), or its duty (0-255) in LINK_MODE_PWM: -
#define LINK_PIN_READ 0x0C     // -: the spare pins' levels now (pin's bit pin)
#define LINK_ANALOG_READ 0x0D  // -: each spare pin's ADC reading, 0-4095 (2 bytes, little-endian; 0 unless analog)
#define LINK_I2C_CONFIG 0x0E   // speed (x 100kHz: 1-4), or 0 for off: - (PB8 SCL, PB9 SDA: pull-ups needed)
#define LINK_I2C 0x0F          // address (7-bit), bytes to read (0-32), then bytes to write (0-32): LINK_I2C_*, then those read
#define LINK_SPI_CONFIG 0x10   // mode (0-3), clock (72MHz >> (1 + this): 0-7), use PA4 as CS (0/1); or 0xFF for off: -
#define LINK_SPI 0x11          // bytes to send (up to 128): as many read back
#define LINK_UART_CONFIG 0x12  // baud (3 bytes, little-endian), or 0 for off: - (PA2 TX, PA3 RX; bytes in: LINK_EV_UART)
#define LINK_UART_OUT 0x13     // bytes to send: room left (bytes, up to 255)
// (commands from 0x40 up are free: for a firmware's own)

#define LINK_MAX_EVENTS 32

// LINK_POLL's events: a kind, then its data
#define LINK_EV_DOWN 1      // a switch pressed: its id
#define LINK_EV_UP 2        // a switch released: its id
#define LINK_EV_MIDI 3      // a byte from MIDI IN
#define LINK_EV_USB_MIDI 4  // a byte of the USB device's MIDI stream
#define LINK_EV_USB 5       // LINK_USB_*
#define LINK_EV_PIN 6       // an input pin changed: its number, | 0x80 if it's high now
#define LINK_EV_UART 7      // a byte from the spare UART (PA3)

#define LINK_USB_DETACHED 0
#define LINK_USB_MIDI 1   // a USB-MIDI device attached
#define LINK_USB_OTHER 2  // something else attached

// LINK_SYNC's first byte
#define LINK_SYNC_STOP 0   // -
#define LINK_SYNC_PULSE 1  // its width (ms): one pulse now
#define LINK_SYNC_CLOCK 2  // BPM x 10 (2 bytes, little-endian), pulses per quarter note, width (ms): until stopped

// LINK_SET's settings
#define LINK_SET_STEPS 1       // encoder steps (quarter cycles) per detent: 1, 2 or 4 (the default)
#define LINK_SET_BRIGHTNESS 2  // the LEDs' brightness limit, 0-255
#define LINK_SET_THRU 3        // 1: MIDI IN echoed to MIDI OUT

// the spare pins: the LINK header's pins 2-9, in that order (pin 0 is its pin 2)
#define LINK_SPARE_PINS 8
#define LINK_PIN_PB8 0  // I2C SCL, PWM, 5V tolerant
#define LINK_PIN_PB9 1  // I2C SDA, PWM, 5V tolerant
#define LINK_PIN_PA2 2  // UART TX, PWM, ADC 2
#define LINK_PIN_PA3 3  // UART RX, PWM, ADC 3
#define LINK_PIN_PA4 4  // SPI NSS (CS), ADC 4
#define LINK_PIN_PA5 5  // SPI SCK, ADC 5
#define LINK_PIN_PA6 6  // SPI MISO, ADC 6
#define LINK_PIN_PA7 7  // SPI MOSI, ADC 7

// LINK_PIN_MODE's modes. Every pin starts as LINK_MODE_INPUT. An input's changes come as LINK_EV_PIN events (read
// every 1ms, not debounced). The I2C, SPI and UART pins are taken by their LINK_*_CONFIG instead
#define LINK_MODE_INPUT 0
#define LINK_MODE_INPUT_PULLUP 1
#define LINK_MODE_INPUT_PULLDOWN 2
#define LINK_MODE_OUTPUT 3     // push-pull
#define LINK_MODE_OUTPUT_OD 4  // open drain (an external pull-up)
#define LINK_MODE_PWM 5        // PB8, PB9: 8-bit at 562kHz (for an RC filter: a CV out); PA2, PA3: 1kHz, for LEDs
#define LINK_MODE_ANALOG 6     // PA2-PA7: an ADC input (LINK_ANALOG_READ), 0-3.3V

// LINK_PINS' abilities
#define LINK_CAN_INPUT 1
#define LINK_CAN_OUTPUT 2
#define LINK_CAN_PWM 4
#define LINK_CAN_ADC 8
#define LINK_CAN_I2C 16
#define LINK_CAN_SPI 32
#define LINK_CAN_UART 64
#define LINK_CAN_5V 128  // 5V tolerant

// LINK_I2C's status
#define LINK_I2C_OK 0
#define LINK_I2C_NACK 1  // no device answered at that address
#define LINK_I2C_DATA_NACK 2
#define LINK_I2C_TIMEOUT 3  // the bus stuck (pull-ups missing?) or I2C off
#define LINK_I2C_MAX 32

// switch ids (and the LEDs': the same order)
#define LINK_SW_KNOB(k) (k)          // a knob's push: k 0-7 (KNOB1-8)
#define LINK_SW_BUTTON(b) (8 + (b))  // a button: b 0-13 (A-N)
#define LINK_SW_KEY(n) (22 + (n))    // a key: n the semitones from the lowest (F), 0-26 (up to G)
#define LINK_SW_FIRST_KEY 22
#define LINK_SWITCHES 49
#define LINK_KNOBS 8
#define LINK_LEDS_N 49

// the CRC-8 both ends use (polynomial 0x07, start 0)
static inline uint8_t link_crc(uint8_t crc, uint8_t b) {
  crc ^= b;
  for (int i = 0; i < 8; i++) {
    crc = crc & 0x80 ? (uint8_t)(crc << 1 ^ 0x07) : (uint8_t)(crc << 1);
  }
  return crc;
}
