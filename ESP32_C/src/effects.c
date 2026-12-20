#include "effects.h"

#include <math.h>
#include <string.h>

#define TWO_PI_F 6.28318530718f

static float clampf(float val, float min_v, float max_v)
{
    if (val < min_v) return min_v;
    if (val > max_v) return max_v;
    return val;
}

// Fait avancer un LFO sinusoïdal et retourne une valeur dans [-1.0, +1.0]
static float lfo_advance(lfo_t *lfo, float dt_sec)
{
    float out = sinf(lfo->phase * TWO_PI_F);
    lfo->phase += lfo->freq_hz * dt_sec;
    while (lfo->phase >= 1.0f) {
        lfo->phase -= 1.0f;
    }
    return out;
}

// Calcule le coefficient de lissage d'un filtre RC : alpha = (2*pi*fc) / (2*pi*fc + fs)
static void filter_update_alpha(simple_filter_t *flt,
                                filter_type_t type,
                                float cutoff_hz,
                                float sample_rate)
{
    flt->type = type;
    float fc = clampf(cutoff_hz, 20.0f, sample_rate * 0.44f);
    float omega = TWO_PI_F * fc;
    flt->alpha = omega / (omega + sample_rate);
}

// Filtre RC 1er ordre : moyenne mobile exponentielle simple
static float filter_process(simple_filter_t *flt, float x)
{
    flt->prev_low += flt->alpha * (x - flt->prev_low);

    if (flt->type == FILTER_TYPE_HIGHPASS) {
        // Signal original moins les graves = aigus seuls
        return x - flt->prev_low;
    }

    if (flt->type == FILTER_TYPE_BANDPASS) {
        // Retire les très graves du signal passe-bas
        flt->prev_low2 += (flt->alpha * 0.25f) * (flt->prev_low - flt->prev_low2);
        return (flt->prev_low - flt->prev_low2) * 1.8f;
    }

    // Passe-bas par défaut (LOWPASS / ACID)
    return flt->prev_low;
}

void effects_init(effects_t *fx, float sample_rate)
{
    if (fx == NULL) return;

    memset(fx, 0, sizeof(*fx));
    fx->sample_rate = (sample_rate > 0.0f) ? sample_rate : 32000.0f;
    fx->osc1_pitch_mult = 1.0f;
    fx->osc2_pitch_mult = 1.0f;
    fx->tremolo_gain = 1.0f;

    filter_update_alpha(&fx->filter, FILTER_TYPE_LOWPASS, 8000.0f, fx->sample_rate);
}

void effects_reset(effects_t *fx)
{
    if (fx == NULL) return;

    fx->vibrato_lfo.phase = 0.0f;
    fx->tremolo_lfo.phase = 0.0f;
    fx->filter.prev_low = 0.0f;
    fx->filter.prev_low2 = 0.0f;
    fx->osc1_pitch_mult = 1.0f;
    fx->osc2_pitch_mult = 1.0f;
    fx->tremolo_gain = 1.0f;
}

void effects_set_modulation(effects_t *fx,
                            mod_type_t type,
                            float vib_rate_hz,
                            float vib_depth_semitones,
                            float trem_rate_hz,
                            float trem_depth)
{
    if (fx == NULL) return;

    fx->mod_type = type;
    fx->vibrato_lfo.freq_hz = clampf(vib_rate_hz, 0.0f, 20.0f);
    fx->vibrato_depth_semitones = clampf(vib_depth_semitones, 0.0f, 2.0f);
    fx->tremolo_lfo.freq_hz = clampf(trem_rate_hz, 0.0f, 20.0f);
    fx->tremolo_depth = clampf(trem_depth, 0.0f, 1.0f);
}

void effects_set_filter(effects_t *fx,
                        bool enabled,
                        filter_type_t type,
                        float cutoff_hz,
                        float resonance,
                        float contour)
{
    if (fx == NULL) return;

    fx->filter_enabled = enabled;
    fx->filter_type = type;
    fx->filter_cutoff_hz = clampf(cutoff_hz, 20.0f, fx->sample_rate * 0.44f);
    fx->filter_resonance = clampf(resonance, 0.0f, 1.0f);
    fx->filter_contour = clampf(contour, 0.0f, 1.0f);

    filter_update_alpha(&fx->filter, type, fx->filter_cutoff_hz, fx->sample_rate);
}

void effects_update_block(effects_t *fx, uint32_t num_samples, float env_peak)
{
    if (fx == NULL || num_samples == 0) return;

    float dt = (float)num_samples / fx->sample_rate;

    // Modulation neutre par défaut
    fx->osc1_pitch_mult = 1.0f;
    fx->osc2_pitch_mult = 1.0f;
    fx->tremolo_gain = 1.0f;

    if (fx->mod_type == MOD_TYPE_VIBRATO && fx->vibrato_depth_semitones > 0.0001f) {
        float lfo = lfo_advance(&fx->vibrato_lfo, dt);
        float mult = powf(2.0f, (lfo * fx->vibrato_depth_semitones) / 12.0f);
        fx->osc1_pitch_mult = mult;
        fx->osc2_pitch_mult = mult;
    } else if (fx->mod_type == MOD_TYPE_CHORUS && fx->vibrato_depth_semitones > 0.0001f) {
        float lfo = lfo_advance(&fx->vibrato_lfo, dt);
        fx->osc2_pitch_mult = powf(2.0f, (lfo * fx->vibrato_depth_semitones) / 12.0f);
    } else if (fx->mod_type == MOD_TYPE_TREMOLO && fx->tremolo_depth > 0.0001f) {
        float lfo = lfo_advance(&fx->tremolo_lfo, dt);
        // Convertit [-1, +1] en [0, 1] pour moduler le volume
        float unipolar = (lfo + 1.0f) * 0.5f;
        fx->tremolo_gain = 1.0f - (unipolar * fx->tremolo_depth);
    }

    // Ajuste la coupure du filtre avec le contour d'enveloppe si actif
    if (fx->filter_enabled) {
        float cutoff = fx->filter_cutoff_hz;
        if (fx->filter_contour > 0.001f) {
            float sweep = clampf(env_peak, 0.0f, 1.0f) * (6000.0f - cutoff) * fx->filter_contour;
            if (sweep > 0.0f) {
                cutoff += sweep;
            }
        }
        filter_update_alpha(&fx->filter, fx->filter_type, cutoff, fx->sample_rate);
    }
}

float effects_process_sample(effects_t *fx, float sample)
{
    if (fx == NULL) return sample;

    float out = sample * fx->tremolo_gain;

    if (fx->filter_enabled) {
        out = filter_process(&fx->filter, out);
    }

    return out;
}
