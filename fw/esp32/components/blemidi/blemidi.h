// MIDI over Bluetooth LE, both ways: the board's a BLE-MIDI device that a phone, tablet or computer connects to (one at
// a time), no pairing needed. Bytes in and out, as link's MIDI: use midi.h to make messages of them.
//
// It needs NimBLE in sdkconfig.defaults (the CONFIG_BT_ lines); without it this all does nothing. Its tasks, and the
// radio's, are on core 0, away from the audio.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Starts it, seen by others as name (the first 29 bytes of it). nvs_flash_init first. False: it couldn't.
bool blemidi_start(const char* name);
// Something's connected.
bool blemidi_connected(void);
// The MIDI bytes that came in (up to n), without waiting: how many. From one task only.
int blemidi_read(uint8_t* out, int n);
// One message out (1-3 bytes, status first). Dropped if nothing's listening.
void blemidi_send(const uint8_t* msg, int n);
