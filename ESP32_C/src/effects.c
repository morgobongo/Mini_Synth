#include "effects.h"

#include <math.h>
#include <string.h>

#define TWO_PI_F 6.28318530718f
#define PI_F 3.14159265359f

static inline float clampf(float val, float min_v, float max_v) {
  if (val < min_v)
    return min_v;
  if (val > max_v)
    return max_v;
  return val;
}

static float lfo_advance(lfo_t *lfo, float dt_sec) {
  float out = sinf(lfo->phase * TWO_PI_F);
  lfo->phase += lfo->freq_hz * dt_sec;
  if (lfo->phase >= 1.0f) {
    lfo->phase -= floorf(lfo->phase);
  }
  return out; // [-1.0, +1.0]
}

static void svf_update_coeffs(svf_filter_t *svf, filter_type_t type,
                              float cutoff_hz, float resonance,
                              float sample_rate) {
  svf->type = type;

  float fc = clampf(cutoff_hz, 20.0f, sample_rate * 0.44f);
  svf->g = tanf(PI_F * fc / sample_rate);

  float res = clampf(resonance, 0.0f, 1.0f);
  svf->k = 2.0f - (res * 1.94f);

  svf->a1 = 1.0f / (1.0f + svf->g * (svf->g + svf->k));
  svf->a2 = svf->g * svf->a1;
  svf->a3 = svf->g * svf->a2;
}

static float svf_process(svf_filter_t *svf, float v0) {
  float v1 = svf->a1 * svf->ic1eq + svf->a2 * (v0 - svf->ic2eq);

  // Saturation type Acid dans la boucle de rétroaction de résonance
  if (svf->type == FILTER_TYPE_ACID) {
    v1 = v1 - (v1 * v1 * v1) * 0.15f;
  }

  float v2 = svf->ic2eq + svf->a2 * svf->ic1eq + svf->a3 * (v0 - svf->ic2eq);
  svf->ic1eq = 2.0f * v1 - svf->ic1eq;
  svf->ic2eq = 2.0f * v2 - svf->ic2eq;

  // Évite les nombres dénormalisés
  if (fabsf(svf->ic1eq) < 1e-6f)
    svf->ic1eq = 0.0f;
  if (fabsf(svf->ic2eq) < 1e-6f)
    svf->ic2eq = 0.0f;

  switch (svf->type) {
  case FILTER_TYPE_BANDPASS:
    return v1 * 2.0f;
  case FILTER_TYPE_HIGHPASS:
    return (v0 - svf->k * v1 - v2) * 1.2f;
  case FILTER_TYPE_ACID:
    return v2 * (1.0f + (1.0f - svf->k) * 0.45f);
  case FILTER_TYPE_LOWPASS:
  default:
    return v2 * (1.0f + (1.0f - svf->k) * 0.2f);
  }
}

void effects_init(effects_t *fx, float sample_rate) {
  if (fx == NULL)
    return;

  memset(fx, 0, sizeof(*fx));
  fx->sample_rate = (sample_rate > 0.0f) ? sample_rate : 32000.0f;
  fx->osc1_pitch_mult = 1.0f;
  fx->osc2_pitch_mult = 1.0f;
  fx->tremolo_gain = 1.0f;

  svf_update_coeffs(&fx->svf, FILTER_TYPE_LOWPASS, 8000.0f, 0.0f,
                    fx->sample_rate);
}

void effects_reset(effects_t *fx) {
  if (fx == NULL)
    return;

  fx->vibrato_lfo.phase = 0.0f;
  fx->tremolo_lfo.phase = 0.0f;
  fx->svf.ic1eq = 0.0f;
  fx->svf.ic2eq = 0.0f;
  fx->osc1_pitch_mult = 1.0f;
  fx->osc2_pitch_mult = 1.0f;
  fx->tremolo_gain = 1.0f;
}

void effects_set_modulation(effects_t *fx, mod_type_t type, float vib_rate_hz,
                            float vib_depth_semitones, float trem_rate_hz,
                            float trem_depth) {
  if (fx == NULL)
    return;

  fx->mod_type = type;
  fx->vibrato_lfo.freq_hz = clampf(vib_rate_hz, 0.0f, 20.0f);
  fx->vibrato_depth_semitones = clampf(vib_depth_semitones, 0.0f, 2.0f);
  fx->tremolo_lfo.freq_hz = clampf(trem_rate_hz, 0.0f, 20.0f);
  fx->tremolo_depth = clampf(trem_depth, 0.0f, 1.0f);
}

void effects_set_filter(effects_t *fx, bool enabled, filter_type_t type,
                        float cutoff_hz, float resonance, float contour) {
  if (fx == NULL)
    return;

  fx->filter_enabled = enabled;
  fx->filter_type = type;
  fx->filter_cutoff_hz = clampf(cutoff_hz, 20.0f, fx->sample_rate * 0.44f);
  fx->filter_resonance = clampf(resonance, 0.0f, 1.0f);
  fx->filter_contour = clampf(contour, 0.0f, 1.0f);

  svf_update_coeffs(&fx->svf, type, fx->filter_cutoff_hz, fx->filter_resonance,
                    fx->sample_rate);
}

void effects_update_block(effects_t *fx, uint32_t num_samples, float env_peak) {
  if (fx == NULL || num_samples == 0)
    return;

  float dt = (float)num_samples / fx->sample_rate;

  // Modulation neutre par défaut
  fx->osc1_pitch_mult = 1.0f;
  fx->osc2_pitch_mult = 1.0f;
  fx->tremolo_gain = 1.0f;

  if (fx->mod_type == MOD_TYPE_VIBRATO &&
      fx->vibrato_depth_semitones > 0.0001f) {
    float lfo = lfo_advance(&fx->vibrato_lfo, dt);
    float semitones = lfo * fx->vibrato_depth_semitones;
    float mult = powf(2.0f, semitones / 12.0f);
    fx->osc1_pitch_mult = mult;
    fx->osc2_pitch_mult = mult;
  } else if (fx->mod_type == MOD_TYPE_CHORUS &&
             fx->vibrato_depth_semitones > 0.0001f) {
    float lfo = lfo_advance(&fx->vibrato_lfo, dt);
    float semitones = lfo * fx->vibrato_depth_semitones;
    fx->osc2_pitch_mult = powf(2.0f, semitones / 12.0f);
  } else if (fx->mod_type == MOD_TYPE_TREMOLO && fx->tremolo_depth > 0.0001f) {
    float lfo = lfo_advance(&fx->tremolo_lfo, dt);
    // Ramène le LFO de [-1, +1] vers [0, 1] et atténue jusqu'à tremolo_depth
    float unipolar = (lfo + 1.0f) * 0.5f;
    fx->tremolo_gain = 1.0f - (unipolar * fx->tremolo_depth);
  }

  // Met à jour la fréquence de coupure avec le balayage d'enveloppe si le
  // filtre est actif
  if (fx->filter_enabled) {
    float cutoff = fx->filter_cutoff_hz;
    if (fx->filter_contour > 0.001f) {
      float sweep = clampf(env_peak, 0.0f, 1.0f) * (6000.0f - cutoff) *
                    fx->filter_contour;
      if (sweep > 0.0f) {
        cutoff += sweep;
      }
    }
    svf_update_coeffs(&fx->svf, fx->filter_type, cutoff, fx->filter_resonance,
                      fx->sample_rate);
  }
}

float effects_process_sample(effects_t *fx, float sample) {
  if (fx == NULL)
    return sample;

  float out = sample * fx->tremolo_gain;

  if (fx->filter_enabled) {
    out = svf_process(&fx->svf, out);
  }

  return out;
}
