// A small polyphonic synth, as a demo and a starting point: SYNTH_VOICES voices of one oscillator (sine, triangle,
// saw, square: the last two band-limited with PolyBLEP), an ADSR envelope, and a resonant low-pass filter (a state
// variable one) per voice. Plain C, floats, no dependencies: render it from an audio callback.
#pragma once

#include <stdint.h>

#define SYNTH_VOICES 8

typedef enum { WAVE_SINE,
               WAVE_TRIANGLE,
               WAVE_SAW,
               WAVE_SQUARE,
               WAVE_COUNT } synth_wave_t;

typedef struct {
  synth_wave_t wave;
  float attack, decay, sustain, release;  // seconds, seconds, 0-1, seconds
  float cutoff;                           // Hz
  float resonance;                        // 0-1
  float volume;                           // 0-1
} synth_patch_t;

typedef struct {
  float phase, inc, env, lp, bp;
  int note, stage;  // stage: 0 off, 1 attack, 2 decay, 3 sustain, 4 release
  uint32_t age;
} synth_voice_t;

typedef struct {
  synth_patch_t patch;
  synth_voice_t v[SYNTH_VOICES];
  float rate;
  uint32_t clock;
} synth_t;

void synth_init(synth_t* s, float rate);
void synth_note_on(synth_t* s, int note, int velocity);
void synth_note_off(synth_t* s, int note);
void synth_all_off(synth_t* s);
// Adds frames of its output (stereo, the same on both) into out.
void synth_render(synth_t* s, int16_t* out, int frames);
// How many voices are sounding.
int synth_active(const synth_t* s);
