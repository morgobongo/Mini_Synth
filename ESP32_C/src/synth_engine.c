#include "synth_engine.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define TWO_PI_F 6.28318530718f

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// Convertit une touche (0..16) et une octave en fréquence (Hz)
// Touche 0 à l'octave 2 = Do central (MIDI 60 = 261,63 Hz)
static float key_to_freq_hz(uint8_t key, int8_t octave)
{
    int midi_note = 60 + (int)key + ((int)octave - 2) * 12;
    return 440.0f * powf(2.0f, (float)(midi_note - 69) / 12.0f);
}

// Formes d'onde de base sur une phase normalisée [0.0, 1.0)
static float osc_sample(waveform_t wave, float phase)
{
    switch (wave) {
        case WAVE_SQUARE:
            return (phase < 0.5f) ? 1.0f : -1.0f;

        case WAVE_SAW:
            return (2.0f * phase) - 1.0f;

        case WAVE_TRIANGLE:
            return 1.0f - (4.0f * fabsf(phase - 0.5f));

        case WAVE_SINE:
        default:
            return sinf(phase * TWO_PI_F);
    }
}

// Bruit blanc simple entre -1.0 et +1.0
static float next_white_noise(void)
{
    return (((float)rand() / (float)RAND_MAX) * 2.0f) - 1.0f;
}

// ---------------------------------------------------------------------------
// ENVELOPPE ADSR
// ---------------------------------------------------------------------------
static void adsr_configure(adsr_t *env,
                           float sample_rate,
                           float attack_ms,
                           float decay_ms,
                           float sustain,
                           float release_ms)
{
    float atk_samples = fmaxf(1.0f, (attack_ms * 0.001f) * sample_rate);
    float dec_samples = fmaxf(1.0f, (decay_ms * 0.001f) * sample_rate);
    float rel_samples = fmaxf(1.0f, (release_ms * 0.001f) * sample_rate);

    env->sustain_level = clampf(sustain, 0.0f, 1.0f);
    env->attack_step = 1.0f / atk_samples;
    env->decay_step = (1.0f - env->sustain_level) / dec_samples;
    env->release_step = fmaxf(env->sustain_level, 0.05f) / rel_samples;
}

static float adsr_next(adsr_t *env)
{
    switch (env->state) {
        case ENV_ATTACK:
            env->level += env->attack_step;
            if (env->level >= 1.0f) {
                env->level = 1.0f;
                env->state = (env->sustain_level < 0.999f) ? ENV_DECAY : ENV_SUSTAIN;
            }
            break;

        case ENV_DECAY:
            env->level -= env->decay_step;
            if (env->level <= env->sustain_level) {
                env->level = env->sustain_level;
                env->state = ENV_SUSTAIN;
            }
            break;

        case ENV_SUSTAIN:
            env->level = env->sustain_level;
            break;

        case ENV_RELEASE:
            env->level -= env->release_step;
            if (env->level <= 0.0f) {
                env->level = 0.0f;
                env->state = ENV_IDLE;
            }
            break;

        case ENV_IDLE:
        default:
            env->level = 0.0f;
            break;
    }
    return env->level;
}

// ---------------------------------------------------------------------------
// API PUBLIQUE
// ---------------------------------------------------------------------------
void synth_engine_init(synth_engine_t *synth, float sample_rate)
{
    if (synth == NULL) return;

    memset(synth, 0, sizeof(*synth));
    synth->sample_rate = (sample_rate > 0.0f) ? sample_rate : 32000.0f;
    synth->octave = SYNTH_DEFAULT_OCTAVE;

    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        synth->voices[v].key = -1;
    }

    effects_init(&synth->effects, synth->sample_rate);
    synth_engine_load_preset(synth, presets_get(0));
}

void synth_engine_load_preset(synth_engine_t *synth, const preset_t *preset)
{
    if (synth == NULL || preset == NULL) return;

    synth->preset = preset;

    // Multiplicateurs d'octave et de désaccordage des deux oscillateurs
    synth->osc1_mult = powf(2.0f, (float)preset->osc1_octave);
    float detune_mult = powf(2.0f, preset->osc2_detune_cents / 1200.0f);
    synth->osc2_mult = powf(2.0f, (float)preset->osc2_octave) * detune_mult;

    // Facteur de lissage du portamento (mode mono)
    if (preset->glide_ms > 0.5f) {
        float glide_samples = (preset->glide_ms * 0.001f) * synth->sample_rate;
        synth->glide_coeff = 1.0f - expf(-4.6f / glide_samples);
    } else {
        synth->glide_coeff = 1.0f;
    }

    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        adsr_configure(&synth->voices[v].env,
                       synth->sample_rate,
                       preset->attack_ms,
                       preset->decay_ms,
                       preset->sustain_level,
                       preset->release_ms);
    }

    // Coupe les voix 1..3 lors du passage en mode monophonique
    if (preset->num_voices <= 1) {
        for (int v = 1; v < SYNTH_MAX_VOICES; v++) {
            synth->voices[v].gate = false;
            synth->voices[v].key = -1;
            synth->voices[v].env.state = ENV_IDLE;
            synth->voices[v].env.level = 0.0f;
        }
    }

    effects_set_modulation(&synth->effects,
                           preset->mod_type,
                           preset->vib_rate_hz,
                           preset->vib_depth_semitones,
                           preset->trem_rate_hz,
                           preset->trem_depth);

    effects_set_filter(&synth->effects,
                       preset->filter_enabled,
                       preset->filter_type,
                       preset->filter_cutoff_hz,
                       preset->filter_resonance,
                       preset->filter_contour);
}

void synth_engine_set_octave(synth_engine_t *synth, int8_t octave)
{
    if (synth == NULL) return;
    if (octave < 1) octave = 1;
    if (octave > 6) octave = 6;
    synth->octave = octave;

    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        if (synth->voices[v].gate && synth->voices[v].key >= 0) {
            float freq = key_to_freq_hz((uint8_t)synth->voices[v].key, synth->octave);
            synth->voices[v].target_freq = freq;
            synth->voices[v].current_freq = freq;
        }
    }
}

void synth_engine_note_on(synth_engine_t *synth, uint8_t key)
{
    if (synth == NULL || synth->preset == NULL || key >= SYNTH_NUM_KEYS) return;

    float freq = key_to_freq_hz(key, synth->octave);

    // Mode monophonique : utilise toujours la voix 0
    if (synth->preset->num_voices <= 1) {
        synth_voice_t *v = &synth->voices[0];
        bool already_playing = v->gate;

        v->key = (int8_t)key;
        v->gate = true;
        v->target_freq = freq;

        if (!already_playing || synth->preset->glide_ms <= 0.5f) {
            v->current_freq = freq;
        }
        if (!already_playing) {
            v->env.state = ENV_ATTACK;
        }
        return;
    }

    // Mode polyphonique (4 voix) : réutilise la touche, sinon voix libre, sinon index tournant
    int slot = -1;
    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        if (synth->voices[v].key == (int8_t)key && synth->voices[v].env.state != ENV_IDLE) {
            slot = v;
            break;
        }
    }
    if (slot < 0) {
        for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
            if (synth->voices[v].env.state == ENV_IDLE) {
                slot = v;
                break;
            }
        }
    }
    if (slot < 0) {
        slot = (int)synth->next_voice;
        synth->next_voice = (uint8_t)((synth->next_voice + 1U) % SYNTH_MAX_VOICES);
    }

    synth_voice_t *v = &synth->voices[slot];
    v->key = (int8_t)key;
    v->gate = true;
    v->current_freq = freq;
    v->target_freq = freq;
    v->env.state = ENV_ATTACK;
}

void synth_engine_note_off(synth_engine_t *synth, uint8_t key)
{
    if (synth == NULL || synth->preset == NULL || key >= SYNTH_NUM_KEYS) return;

    int max_voices = (synth->preset->num_voices <= 1) ? 1 : SYNTH_MAX_VOICES;
    for (int v = 0; v < max_voices; v++) {
        if (synth->voices[v].gate && synth->voices[v].key == (int8_t)key) {
            synth->voices[v].gate = false;
            if (synth->voices[v].env.state != ENV_IDLE) {
                synth->voices[v].env.state = ENV_RELEASE;
            }
        }
    }
}

void synth_engine_all_notes_off(synth_engine_t *synth)
{
    if (synth == NULL) return;
    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        synth->voices[v].gate = false;
        if (synth->voices[v].env.state != ENV_IDLE) {
            synth->voices[v].env.state = ENV_RELEASE;
        }
    }
}

void synth_engine_render_u8(synth_engine_t *synth, uint8_t *out_buf, size_t num_samples)
{
    if (synth == NULL || out_buf == NULL || num_samples == 0) return;

    if (synth->preset == NULL) {
        memset(out_buf, 128, num_samples);
        return;
    }

    const preset_t *p = synth->preset;
    float inv_sr = 1.0f / synth->sample_rate;
    float headroom = (p->num_voices > 1) ? 0.45f : 0.85f;
    bool is_mono = (p->num_voices <= 1);
    int max_voices = is_mono ? 1 : SYNTH_MAX_VOICES;

    // Met à jour les LFO et le filtre une fois par bloc
    effects_update_block(&synth->effects, (uint32_t)num_samples, synth->last_env_peak);
    float f1_scale = synth->osc1_mult * effects_get_osc1_pitch_mult(&synth->effects);
    float f2_scale = synth->osc2_mult * effects_get_osc2_pitch_mult(&synth->effects);

    float block_env_peak = 0.0f;

    for (size_t i = 0; i < num_samples; i++) {
        float mix = 0.0f;

        for (int v = 0; v < max_voices; v++) {
            synth_voice_t *voice = &synth->voices[v];
            if (voice->env.state == ENV_IDLE) continue;

            // Lissage progressif de la hauteur (portamento en mode mono)
            if (is_mono && synth->glide_coeff < 1.0f) {
                voice->current_freq += (voice->target_freq - voice->current_freq) * synth->glide_coeff;
            } else {
                voice->current_freq = voice->target_freq;
            }

            float s1 = osc_sample(p->osc1_wave, voice->osc1_phase);
            voice->osc1_phase += clampf(voice->current_freq * f1_scale * inv_sr, 0.0f, 0.45f);
            if (voice->osc1_phase >= 1.0f) voice->osc1_phase -= 1.0f;

            float voice_sig = s1 * p->osc1_level;

            if (p->osc2_level > 0.001f || p->ring_mod_level > 0.001f) {
                float s2 = osc_sample(p->osc2_wave, voice->osc2_phase);
                voice->osc2_phase += clampf(voice->current_freq * f2_scale * inv_sr, 0.0f, 0.45f);
                if (voice->osc2_phase >= 1.0f) voice->osc2_phase -= 1.0f;

                voice_sig += s2 * p->osc2_level;
                if (p->ring_mod_level > 0.001f) {
                    voice_sig += (s1 * s2) * p->ring_mod_level;
                }
            }

            if (p->noise_level > 0.001f) {
                voice_sig += next_white_noise() * p->noise_level;
            }

            float env = adsr_next(&voice->env);
            if (env > block_env_peak) block_env_peak = env;

            mix += voice_sig * env;
        }

        mix *= headroom;
        mix = effects_process_sample(&synth->effects, mix);
        mix *= p->master_volume;
        mix = clampf(mix, -1.0f, 1.0f);

        // Conversion flottant [-1.0..1.0] -> DAC 8 bits [0..255]
        int dac_val = 128 + (int)(mix * 127.0f);
        if (dac_val < 0) dac_val = 0;
        if (dac_val > 255) dac_val = 255;
        out_buf[i] = (uint8_t)dac_val;
    }

    synth->last_env_peak = block_env_peak;
}
