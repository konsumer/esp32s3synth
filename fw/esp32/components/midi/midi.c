#include "midi.h"

// data bytes after a status
static int length(uint8_t s) {
  if (s < 0xF0) {
    return (s & 0xE0) == 0xC0 ? 1 : 2;  // (program change and channel pressure: 1)
  }
  return s == 0xF2 ? 2 : (s == 0xF1 || s == 0xF3) ? 1
                                                  : 0;
}

bool midi_parse(midi_parser_t* p, uint8_t b, midi_msg_t* m) {
  if (b >= 0xF8) {  // real time: any time, alone
    *m = (midi_msg_t){b, 0, 0};
    return true;
  }
  if (b & 0x80) {
    p->sysex = b == 0xF0;
    p->n = 0;
    p->running = b == 0xF0 || b == 0xF7 ? 0 : b;
    if (b > 0xF0 && b != 0xF7 && length(b) == 0) {  // (tune request)
      p->running = 0;
      *m = (midi_msg_t){b, 0, 0};
      return true;
    }
    return false;
  }
  if (p->sysex || !p->running) {
    return false;
  }
  p->d[p->n++] = b;
  int need = length(p->running);
  if (p->n < need) {
    return false;
  }
  p->n = 0;
  *m = (midi_msg_t){p->running, p->d[0], need == 2 ? p->d[1] : 0};
  if ((m->status & 0xF0) == MIDI_NOTE_ON && m->d2 == 0) {
    m->status = MIDI_NOTE_OFF | (m->status & 0x0F);
  }
  if (p->running >= 0xF0) {
    p->running = 0;  // (system common messages have no running status)
  }
  return true;
}

int midi_encode(const midi_msg_t* m, uint8_t out[3]) {
  int n = length(m->status);
  out[0] = m->status;
  out[1] = m->d1 & 0x7F;
  out[2] = m->d2 & 0x7F;
  return n + 1;
}
