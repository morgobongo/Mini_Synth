#include "synth_engine.h"

#include <math.h>
#include <string.h>

#define TWO_PI_F    6.28318530718f
#define SINE_LUT_N  256

static float s_sine_lut[SINE_LUT_N + 1];
static bool  s_lut_initialized = false;

static void init_sine_lut(void)
{
    if (s_lut_initialized) return;
    for (int i = 0; i <= SINE_LUT_N; i++) {
        s_sine_lut[i] = sinf(((float)i / (float)SINE_LUT_N) * TWO_PI_F);
    }
    s_lut_initialized = true;
}

static inline float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// Convertit un index de touche (0..16) et une octave (2..4) en fréquence (Hz).
// Touche 0 à l'octave 2 = C4 (261,63 Hz), à l'octave 3 = C5 (523,25 Hz).
static float key_to_freq_hz(uint8_t key, int8_t octave)
{
    int midi_note = 60 + (int)key + ((int)octave - 2) * 12;
    return 440.0f * powf(2.0f, (float)(midi_note - 69) / 12.0f);
}

// Résidu PolyBLEP pour limiter le repliement des ondes carrées et dents de scie
static inline float poly_blep(float t, float dt)
{
    if (dt <= 0.0f) return 0.0f;
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    } else if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static inline float osc_sample(waveform_t wave, float phase, float dt)
{
    switch (wave) {
        case WAVE_SQUARE: {
            float y = (phase < 0.5f) ? 1.0f : -1.0f;
            y += poly_blep(phase, dt);
            float shifted = phase + 0.5f;
            if (shifted >= 1.0f) shifted -= 1.0f;
            y -= poly_blep(shifted, dt);
            return y;
        }
        case WAVE_SAW: {
            float y = 2.0f * phase - 1.0f;
            y -= poly_blep(phase, dt);
            return y;
        }
        case WAVE_TRIANGLE: {
            return 1.0f - 4.0f * fabsf(phase - 0.5f);
        }
        case WAVE_SINE:
        default: {
            float idx_f = phase * (float)SINE_LUT_N;
            int idx = (int)idx_f;
            float frac = idx_f - (float)idx;
            return s_sine_lut[idx] + frac * (s_sine_lut[idx + 1] - s_sine_lut[idx]);
        }
    }
}

static inline float next_white_noise(uint16_t *lfsr)
{
    uint16_t x = *lfsr;
    if (x & 1U) {
        x = (uint16_t)((x >> 1) ^ 0xB400U);
    } else {
        x >>= 1;
    }
    *lfsr = x;
    return ((float)(x & 0xFFU) * (1.0f / 127.5f)) - 1.0f;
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

static inline void adsr_gate_on(adsr_t *env)
{
    env->state = ENV_ATTACK;
}

static inline void adsr_gate_off(adsr_t *env)
{
    if (env->state != ENV_IDLE) {
        env->state = ENV_RELEASE;
    }
}

static inline float adsr_next(adsr_t *env)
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
// PILE DE NOTES MONOPHONIQUE
// ---------------------------------------------------------------------------
static void mono_stack_remove(synth_engine_t *synth, uint8_t key)
{
    uint8_t write_idx = 0;
    for (uint8_t i = 0; i < synth->mono_stack_len; i++) {
        if (synth->mono_stack[i] != key) {
            synth->mono_stack[write_idx++] = synth->mono_stack[i];
        }
    }
    synth->mono_stack_len = write_idx;
}

static void mono_stack_push(synth_engine_t *synth, uint8_t key)
{
    mono_stack_remove(synth, key);
    if (synth->mono_stack_len < SYNTH_NUM_KEYS) {
        synth->mono_stack[synth->mono_stack_len++] = key;
    }
}

// ---------------------------------------------------------------------------
// API PUBLIQUE
// ---------------------------------------------------------------------------
void synth_engine_init(synth_engine_t *synth, float sample_rate)
{
    if (synth == NULL) return;

    init_sine_lut();
    memset(synth, 0, sizeof(*synth));

    synth->sample_rate = (sample_rate > 0.0f) ? sample_rate : 32000.0f;
    synth->octave = SYNTH_DEFAULT_OCTAVE;
    synth->noise_lfsr = 0xACE1U;

    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        synth->voices[v].key = -1;
    }

    effects_init(&synth->effects, synth->sample_rate);
    preset_t initial_preset;
    presets_get_copy(0, &initial_preset);
    synth_engine_load_preset(synth, &initial_preset);
}

static void apply_preset_params(synth_engine_t *synth, const preset_t *preset, bool reset_voices)
{
    if (synth == NULL || preset == NULL) return;

    uint8_t prev_voices = (synth->preset != NULL) ? synth->preset->num_voices : preset->num_voices;
    synth->active_preset = *preset;
    synth->preset = &synth->active_preset;

    // Précalcule les multiplicateurs de fréquence des oscillateurs
    synth->osc1_mult = powf(2.0f, (float)synth->active_preset.osc1_octave);
    float detune_mult = powf(2.0f, synth->active_preset.osc2_detune_cents / 1200.0f);
    synth->osc2_mult = powf(2.0f, (float)synth->active_preset.osc2_octave) * detune_mult;

    // Facteur de lissage exponentiel du portamento (~99 % atteint en glide_ms)
    if (synth->active_preset.glide_ms > 0.5f) {
        float glide_samples = (synth->active_preset.glide_ms * 0.001f) * synth->sample_rate;
        synth->glide_coeff = 1.0f - expf(-4.6f / glide_samples);
    } else {
        synth->glide_coeff = 1.0f;
    }

    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        adsr_configure(&synth->voices[v].env,
                       synth->sample_rate,
                       synth->active_preset.attack_ms,
                       synth->active_preset.decay_ms,
                       synth->active_preset.sustain_level,
                       synth->active_preset.release_ms);
    }

    // Relâche les voix supplémentaires lors d'un changement de preset ou d'un passage poly -> mono
    if (reset_voices) {
        synth->mono_stack_len = 0;
    }
    if (synth->active_preset.num_voices <= 1 && (reset_voices || prev_voices > 1)) {
        for (int v = 1; v < SYNTH_MAX_VOICES; v++) {
            synth->voices[v].gate = false;
            synth->voices[v].key = -1;
            adsr_gate_off(&synth->voices[v].env);
        }
    }

    effects_set_modulation(&synth->effects,
                           synth->active_preset.mod_type,
                           synth->active_preset.vib_rate_hz,
                           synth->active_preset.vib_depth_semitones,
                           synth->active_preset.trem_rate_hz,
                           synth->active_preset.trem_depth);

    effects_set_filter(&synth->effects,
                       synth->active_preset.filter_enabled,
                       synth->active_preset.filter_type,
                       synth->active_preset.filter_cutoff_hz,
                       synth->active_preset.filter_resonance,
                       synth->active_preset.filter_contour);
}

void synth_engine_load_preset(synth_engine_t *synth, const preset_t *preset)
{
    apply_preset_params(synth, preset, true);
}

void synth_engine_update_preset(synth_engine_t *synth, const preset_t *preset)
{
    apply_preset_params(synth, preset, false);
}

void synth_engine_set_octave(synth_engine_t *synth, int8_t octave)
{
    if (synth == NULL) return;
    if (octave < 1) octave = 1;
    if (octave > 6) octave = 6;
    synth->octave = octave;

    // Réaccorde immédiatement les notes maintenues sur la nouvelle octave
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

    if (synth->preset->num_voices <= 1) {
        // MODE MONOPHONIQUE : priorité à la dernière note avec portamento legato
        bool was_held = (synth->mono_stack_len > 0);
        mono_stack_push(synth, key);

        synth_voice_t *v = &synth->voices[0];
        v->key = (int8_t)key;
        v->gate = true;
        v->target_freq = freq;

        if (!was_held && v->env.state == ENV_IDLE) {
            v->current_freq = freq;
            adsr_gate_on(&v->env);
        } else if (!was_held) {
            // Ré-appui pendant le relâchement : portamento si actif et redéclenchement de l'enveloppe
            if (synth->preset->glide_ms <= 0.5f) {
                v->current_freq = freq;
            }
            adsr_gate_on(&v->env);
        } else {
            // Legato : conserve le maintien d'enveloppe et glisse vers la nouvelle hauteur
            if (synth->preset->glide_ms <= 0.5f) {
                v->current_freq = freq;
            }
        }
        return;
    }

    // MODE POLYPHONIQUE : allocation sur 4 voix
    int slot = -1;

    // 1. Réutilise une voix qui joue déjà cette touche
    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        if (synth->voices[v].key == (int8_t)key && synth->voices[v].env.state != ENV_IDLE) {
            slot = v;
            break;
        }
    }

    // 2. Cherche une voix libre
    if (slot < 0) {
        for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
            if (synth->voices[v].env.state == ENV_IDLE) {
                slot = v;
                break;
            }
        }
    }

    // 3. Vole la voix en relâchement la plus faible
    if (slot < 0) {
        float min_level = 2.0f;
        for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
            if (synth->voices[v].env.state == ENV_RELEASE && synth->voices[v].env.level < min_level) {
                min_level = synth->voices[v].env.level;
                slot = v;
            }
        }
    }

    // 4. Vole la voix active la plus ancienne
    if (slot < 0) {
        uint32_t oldest = UINT32_MAX;
        for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
            if (synth->voices[v].age < oldest) {
                oldest = synth->voices[v].age;
                slot = v;
            }
        }
    }

    if (slot >= 0) {
        synth_voice_t *v = &synth->voices[slot];
        v->key = (int8_t)key;
        v->gate = true;
        v->age = ++synth->voice_age_counter;
        v->current_freq = freq;
        v->target_freq = freq;
        adsr_gate_on(&v->env);
    }
}

void synth_engine_note_off(synth_engine_t *synth, uint8_t key)
{
    if (synth == NULL || synth->preset == NULL || key >= SYNTH_NUM_KEYS) return;

    if (synth->preset->num_voices <= 1) {
        mono_stack_remove(synth, key);
        synth_voice_t *v = &synth->voices[0];

        if (synth->mono_stack_len > 0) {
            // Revient à la touche précédente encore maintenue
            uint8_t prev_key = synth->mono_stack[synth->mono_stack_len - 1];
            float freq = key_to_freq_hz(prev_key, synth->octave);
            v->key = (int8_t)prev_key;
            v->target_freq = freq;
            if (synth->preset->glide_ms <= 0.5f) {
                v->current_freq = freq;
            }
        } else {
            v->gate = false;
            adsr_gate_off(&v->env);
        }
        return;
    }

    // Relâchement en mode polyphonique
    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        if (synth->voices[v].gate && synth->voices[v].key == (int8_t)key) {
            synth->voices[v].gate = false;
            adsr_gate_off(&synth->voices[v].env);
        }
    }
}

void synth_engine_all_notes_off(synth_engine_t *synth)
{
    if (synth == NULL) return;
    synth->mono_stack_len = 0;
    for (int v = 0; v < SYNTH_MAX_VOICES; v++) {
        synth->voices[v].gate = false;
        adsr_gate_off(&synth->voices[v].env);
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
    const float inv_sr = 1.0f / synth->sample_rate;
    const float poly_headroom = (p->num_voices > 1) ? 0.45f : 0.85f;
    const bool use_osc2 = (p->osc2_level > 0.001f) || (p->ring_mod_level > 0.001f);
    const bool use_ring = (p->ring_mod_level > 0.001f);
    const bool use_noise = (p->noise_level > 0.001f);
    const bool is_mono = (p->num_voices <= 1);
    const int max_voices = is_mono ? 1 : SYNTH_MAX_VOICES;

    // Fait avancer les LFO et met à jour le filtre une fois par bloc
    effects_update_block(&synth->effects, (uint32_t)num_samples, synth->last_env_peak);
    const float f1_scale = synth->osc1_mult * effects_get_osc1_pitch_mult(&synth->effects);
    const float f2_scale = synth->osc2_mult * effects_get_osc2_pitch_mult(&synth->effects);

    float block_env_peak = 0.0f;

    for (size_t i = 0; i < num_samples; i++) {
        float mix = 0.0f;

        for (int v = 0; v < max_voices; v++) {
            synth_voice_t *voice = &synth->voices[v];
            if (voice->env.state == ENV_IDLE) {
                continue;
            }

            // Lissage de portamento (mode mono)
            if (is_mono && synth->glide_coeff < 1.0f) {
                voice->current_freq += (voice->target_freq - voice->current_freq) * synth->glide_coeff;
            } else {
                voice->current_freq = voice->target_freq;
            }

            float dt1 = clampf(voice->current_freq * f1_scale * inv_sr, 0.0f, 0.45f);
            float s1 = osc_sample(p->osc1_wave, voice->osc1_phase, dt1);
            voice->osc1_phase += dt1;
            if (voice->osc1_phase >= 1.0f) voice->osc1_phase -= 1.0f;

            float voice_sig = s1 * p->osc1_level;

            if (use_osc2) {
                float dt2 = clampf(voice->current_freq * f2_scale * inv_sr, 0.0f, 0.45f);
                float s2 = osc_sample(p->osc2_wave, voice->osc2_phase, dt2);
                voice->osc2_phase += dt2;
                if (voice->osc2_phase >= 1.0f) voice->osc2_phase -= 1.0f;

                voice_sig += s2 * p->osc2_level;
                if (use_ring) {
                    voice_sig += (s1 * s2) * p->ring_mod_level;
                }
            }

            if (use_noise) {
                voice_sig += next_white_noise(&synth->noise_lfsr) * p->noise_level;
            }

            float env = adsr_next(&voice->env);
            if (env > block_env_peak) {
                block_env_peak = env;
            }

            mix += voice_sig * env;
        }

        // Marge de dynamique + effets post-mixage (trémolo + filtre SVF optionnel)
        mix *= poly_headroom;
        mix = effects_process_sample(&synth->effects, mix);
        mix *= p->master_volume;

        // Limiteur doux pour éviter l'écrêtage numérique sur le DAC 8 bits
        if (mix > 0.85f) {
            mix = 0.85f + (mix - 0.85f) * 0.25f;
        } else if (mix < -0.85f) {
            mix = -0.85f + (mix + 0.85f) * 0.25f;
        }
        mix = clampf(mix, -1.0f, 1.0f);

        int dac_val = 128 + (int)(mix * 127.0f);
        if (dac_val < 0) dac_val = 0;
        if (dac_val > 255) dac_val = 255;
        out_buf[i] = (uint8_t)dac_val;
    }

    synth->last_env_peak = block_env_peak;
}
