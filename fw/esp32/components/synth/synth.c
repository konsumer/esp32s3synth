#include "synth.h"

#include <math.h>
#include <stddef.h>

#define PI 3.14159265f

void synth_init(synth_t* s, float rate) {
  *s = (synth_t){.rate = rate};
  s->patch = (synth_patch_t){WAVE_SAW, 0.005f, 0.3f, 0.6f, 0.4f, 2500, 0.3f, 0.5f};
}

static float mtof(int n) {
  return 440.0f * powf(2.0f, (n - 69) / 12.0f);
}

void synth_note_on(synth_t* s, int note, int velocity) {
  // the voice with that note, or a free one, or the oldest
  synth_voice_t* v = NULL;
  for (int i = 0; i < SYNTH_VOICES && !v; i++) {
    if (s->v[i].stage && s->v[i].note == note) {
      v = &s->v[i];
    }
  }
  for (int i = 0; i < SYNTH_VOICES && !v; i++) {
    if (!s->v[i].stage) {
      v = &s->v[i];
    }
  }
  if (!v) {
    v = &s->v[0];
    for (int i = 1; i < SYNTH_VOICES; i++) {
      if (s->v[i].age < v->age) {
        v = &s->v[i];
      }
    }
  }
  (void)velocity;  // (a firmware would scale the envelope with it)
  v->note = note;
  v->inc = mtof(note) / s->rate;
  v->stage = 1;
  v->age = ++s->clock;
}

void synth_note_off(synth_t* s, int note) {
  for (int i = 0; i < SYNTH_VOICES; i++) {
    if (s->v[i].stage && s->v[i].stage < 4 && s->v[i].note == note) {
      s->v[i].stage = 4;
    }
  }
}

void synth_all_off(synth_t* s) {
  for (int i = 0; i < SYNTH_VOICES; i++) {
    if (s->v[i].stage) {
      s->v[i].stage = 4;
    }
  }
}

int synth_active(const synth_t* s) {
  int n = 0;
  for (int i = 0; i < SYNTH_VOICES; i++) {
    n += s->v[i].stage != 0;
  }
  return n;
}

// PolyBLEP: smooths a step at phase 0 (t: the phase, dt: its step)
static float blep(float t, float dt) {
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1;
  }
  if (t > 1 - dt) {
    t = (t - 1) / dt;
    return t * t + t + t + 1;
  }
  return 0;
}

static float osc(synth_voice_t* v, synth_wave_t w) {
  float t = v->phase, dt = v->inc;
  switch (w) {
    case WAVE_SINE:
      return sinf(2 * PI * t);
    case WAVE_TRIANGLE:
      return t < 0.5f ? 4 * t - 1 : 3 - 4 * t;
    case WAVE_SAW:
      return 2 * t - 1 - blep(t, dt);
    default: {
      float sq = t < 0.5f ? 1 : -1;
      float t2 = t + 0.5f;
      return sq + blep(t, dt) - blep(t2 - (t2 >= 1), dt);
    }
  }
}

void synth_render(synth_t* s, int16_t* out, int frames) {
  const synth_patch_t* p = &s->patch;
  // per-sample envelope steps (linear attack, exponential decay and release)
  float att = 1.0f / (p->attack * s->rate + 1);
  float dec = 1 - expf(-5.0f / (p->decay * s->rate + 1));
  float rel = 1 - expf(-5.0f / (p->release * s->rate + 1));
  float f = 2 * sinf(PI * fminf(p->cutoff, s->rate * 0.2f) / s->rate);
  float q = 1.9f * (1 - p->resonance) + 0.1f;
  float gain = p->volume * 0.25f * 32767;
  for (int i = 0; i < SYNTH_VOICES; i++) {
    synth_voice_t* v = &s->v[i];
    if (!v->stage) {
      continue;
    }
    for (int n = 0; n < frames; n++) {
      switch (v->stage) {
        case 1:
          v->env += att;
          if (v->env >= 1) {
            v->env = 1;
            v->stage = 2;
          }
          break;
        case 2:
          v->env += (p->sustain - v->env) * dec;
          if (v->env - p->sustain < 0.001f)
            v->stage = 3;
          break;
        case 4:
          v->env -= v->env * rel;
          if (v->env < 0.0005f) {
            v->env = 0;
            v->stage = 0;
          }
          break;
      }
      float x = osc(v, p->wave);
      v->phase += v->inc;
      v->phase -= v->phase >= 1;
      // the filter (Chamberlin state variable)
      float hp = x - v->lp - q * v->bp;
      v->bp += f * hp;
      v->lp += f * v->bp;
      int y = out[2 * n] + (int)(v->lp * v->env * gain);
      y = y > 32767 ? 32767 : y < -32768 ? -32768
                                         : y;
      out[2 * n] = out[2 * n + 1] = (int16_t)y;
      if (!v->stage) {
        break;
      }
    }
  }
}
