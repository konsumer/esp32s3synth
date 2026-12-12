// BLE-MIDI packets to plain MIDI bytes, and back (the timestamps go in and out here). Plain C, no Bluetooth.
#pragma once

#include <stdint.h>

// A packet's MIDI bytes into out (room for n): how many. 0: not a BLE-MIDI packet.
int ble_packet_decode(const uint8_t* p, int n, uint8_t* out);
// One message (n bytes, status first) as a packet into out (room for n + 2), at a time in ms: its length.
int ble_packet_encode(uint32_t ms, const uint8_t* msg, int n, uint8_t* out);
