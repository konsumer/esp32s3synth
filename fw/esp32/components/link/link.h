// The host board's CH32V203, over LINK (IO2: one wire) and its reset (IO3): the knobs, buttons, keys, MIDI IN/OUT,
// the USB host port, the LEDs and sync out. fw/common/hostproto.h is the protocol; hw/README.md the details.
//
//   link_start(true);  // (flashes it first if its firmware isn't this one's)
//   link_poll(&ev, ...) in a loop: what happened since
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "hostproto.h"

typedef enum { LINK_DOWN,
               LINK_UP,
               LINK_TURN,
               LINK_MIDI_IN,
               LINK_USB_MIDI_IN,
               LINK_USB,
               LINK_PIN,
               LINK_UART_IN } link_event_kind_t;

typedef struct {
  link_event_kind_t kind;
  uint8_t id;   // DOWN/UP: the switch (LINK_SW_*); TURN: the knob (0-7); USB: LINK_USB_*; PIN: the pin (LINK_PIN_*)
  int8_t turn;  // TURN: detents, + clockwise
  uint8_t b;    // MIDI_IN/USB_MIDI_IN/UART_IN: the byte; PIN: its level now (0/1)
} link_event_t;

// Starts it: the app (its firmware), or false if it didn't answer. update: flash the CH32V203 first if it didn't
// answer with this firmware's LINK_FW_VERSION (and this firmware has one: fw/ch32 built before it).
bool link_start(bool update);
bool link_ok(void);
// The firmware's version HELLO answered.
int link_version(void);

// Asks what happened (call every few ms): up to max events into ev. Returns how many (0 if it didn't answer).
int link_poll(link_event_t* ev, int max);
// An event that didn't happen (for tests: devtools' press, turn, midi): link_poll gives it next, CH32V203 or not.
void link_inject(const link_event_t* e);
// Any command (hostproto.h), its answer's data in ans (LINK_MAX_DATA): its length, or -1 (no answer).
int link_ask(uint8_t cmd, const uint8_t* data, int n, uint8_t* ans);
// The switches down now, LINK_SWITCHES bits (id's bit id % 8 of byte id / 8). False: it didn't answer.
bool link_state(uint8_t bits[(LINK_SWITCHES + 7) / 8]);

// Sends bytes to MIDI OUT (or the USB device's MIDI). False: it didn't take them all (no room, or no answer).
bool link_midi_out(const uint8_t* b, int n);
bool link_usb_midi_out(const uint8_t* b, int n);
// Sets LEDs first.. first+n-1 (LINK_SW_* numbers) to rgb (3 bytes each).
bool link_leds(int first, const uint8_t* rgb, int n);
// Sync out: one pulse (ms wide), a clock (BPM, pulses per quarter note, ms wide), or stopped.
bool link_sync_pulse(int ms);
bool link_sync_clock(float bpm, int ppq, int ms);
bool link_sync_stop(void);
bool link_set(uint8_t setting, uint8_t value);

// The spare pins (the LINK header, J11), Firmata-style: pin is LINK_PIN_* (0-7), mode LINK_MODE_*. An input's changes come as
// LINK_PIN events from link_poll. False: no answer (or, for a mode, the pin can't do it).
typedef struct {
  char port;    // 'A'-'D'
  uint8_t num;  // its number in the port
  uint8_t can;  // LINK_CAN_*
} link_pin_info_t;
bool link_pins(link_pin_info_t info[LINK_SPARE_PINS]);
bool link_pin_mode(int pin, int mode);
bool link_pin_write(int pin, int value);  // 0/1, or 0-255 in LINK_MODE_PWM
int link_pin_read(void);                  // the levels (pin's bit pin), or -1
// Each pin's ADC reading (0-4095, 3.3V full scale; 0 unless the pin's in LINK_MODE_ANALOG).
bool link_analog_read(uint16_t v[LINK_SPARE_PINS]);

// I2C on PB8 (SCL) and PB9 (SDA), which need pull-ups (4.7k to 3.3V). speed: x 100kHz (1-4), 0 for off.
bool link_i2c_config(int speed);
// Writes w (up to LINK_I2C_MAX bytes), then reads nr into r (a repeated start between), at the 7-bit addr. Returns
// LINK_I2C_* (LINK_I2C_OK: done), or -1 if it didn't answer.
int link_i2c(uint8_t addr, const uint8_t* w, int nw, uint8_t* r, int nr);

// SPI on PA5 (SCK), PA6 (MISO), PA7 (MOSI): mode 0-3, clock 72MHz >> (1 + clock), cs: PA4 low around each transfer.
// mode 0xFF: off.
bool link_spi_config(int mode, int clock, bool cs);
// Sends n bytes (up to 128) of w, reading as many into r (NULL: dropped).
bool link_spi(const uint8_t* w, uint8_t* r, int n);

// A UART on PA2 (TX) and PA3 (RX), 8N1; 0 for off. Bytes in come as LINK_UART_IN events (b).
bool link_uart_config(uint32_t baud);
bool link_uart_out(const uint8_t* b, int n);

// Resets it into its app, or (boot) its ROM's bootloader.
void link_reset(bool boot);
// Flashes the CH32V203 with bin (its ROM's bootloader, over LINK), then starts it. NULL: this firmware's. Returns
// false if it failed (it's left in its bootloader: run it again). Takes a few seconds.
bool ch32_flash(const uint8_t* bin, int len);
// Called as ch32_flash goes (from its task): how far (0-100) and what it's doing. NULL: nothing.
typedef void (*ch32_progress_t)(int percent, const char* what);
void ch32_flash_progress(ch32_progress_t cb);
// Why the last ch32_flash failed ("" if it didn't).
const char* ch32_flash_error(void);
// The firmware this one carries for the CH32V203 (LINK_FW_VERSION), or false if it has none (fw/ch32 not built).
bool ch32_have_firmware(void);
