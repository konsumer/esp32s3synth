#include "packet.h"

#include <stdbool.h>
#include <string.h>

// a packet: a header (the timestamp's high 6 bits), then messages, each after a timestamp byte (its low 7 bits). Both
// have the top bit set, as a status does: of two such bytes in a row, the first is the timestamp. Running status can
// leave out the status, or the timestamp too; a SysEx that goes on from the last packet starts with its data.
int ble_packet_decode(const uint8_t* p, int n, uint8_t* out) {
  if (n < 2 || !(p[0] & 0x80)) {
    return 0;
  }
  int len = 0;
  bool stamped = false;
  for (int i = 1; i < n; i++) {
    if (p[i] & 0x80 && !stamped) {
      stamped = true;
      continue;
    }
    stamped = false;
    out[len++] = p[i];
  }
  return len;
}

int ble_packet_encode(uint32_t ms, const uint8_t* msg, int n, uint8_t* out) {
  out[0] = 0x80 | (ms >> 7 & 0x3F);
  out[1] = 0x80 | (ms & 0x7F);
  memcpy(out + 2, msg, n);
  return n + 2;
}
