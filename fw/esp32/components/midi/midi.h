// MIDI messages from bytes (running status, real-time bytes in between, SysEx skipped) and to bytes. Plain C, no
// transport: feed it the bytes from wherever they come (LINK's MIDI IN or USB events, BLE, USB device).
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint8_t status;  // 0x80-0xEF (channel in the low 4 bits), or 0xF1-0xFF
  uint8_t d1, d2;
} midi_msg_t;

#define MIDI_NOTE_OFF 0x80
#define MIDI_NOTE_ON 0x90
#define MIDI_CC 0xB0
#define MIDI_PROGRAM 0xC0
#define MIDI_BEND 0xE0
#define MIDI_CLOCK 0xF8
#define MIDI_START 0xFA
#define MIDI_CONTINUE 0xFB
#define MIDI_STOP 0xFC

typedef struct {
  uint8_t running, n, d[2];
  bool sysex;
} midi_parser_t;

// One byte in: true when it finished a message (in *m). A note on with velocity 0 comes out as a note off.
bool midi_parse(midi_parser_t* p, uint8_t b, midi_msg_t* m);
// The message's bytes (1-3) into out: how many.
int midi_encode(const midi_msg_t* m, uint8_t out[3]);
