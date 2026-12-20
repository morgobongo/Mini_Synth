#include "presets.h"

#include <string.h>

// BEGIN_FACTORY_PRESETS
#define PRESETS_BANK_ID "bank_2"
#define PRESETS_BANK_NAME "Bank 1"
#define PRESETS_BANK_HASH 0x0348941EUL

static const preset_t FACTORY_PRESETS[PRESETS_COUNT] = {
    // 0 : Lead #1 (mono)
    {
        .name = "Lead #1",
        .num_voices = 1,
        .osc1_wave = WAVE_SQUARE, .osc1_octave = 0, .osc1_level = 1.0f,
        .osc2_wave = WAVE_SQUARE, .osc2_octave = 0, .osc2_detune_cents = 0.0f, .osc2_level = 0.0f,
        .noise_level = 0.0f, .ring_mod_level = 0.0f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 5.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f, .trem_depth = 0.0f,
        .master_volume = 0.55f,
    },
    // 1 : Lead vibe (mono)
    {
        .name = "Lead vibe",
        .num_voices = 1,
        .osc1_wave = WAVE_SQUARE, .osc1_octave = 0, .osc1_level = 1.0f,
        .osc2_wave = WAVE_SAW, .osc2_octave = 1, .osc2_detune_cents = 0.0f, .osc2_level = 0.44f,
        .noise_level = 0.03f, .ring_mod_level = 0.65f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 5.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_VIBRATO,
        .vib_rate_hz = 4.4f, .vib_depth_semitones = 0.12f,
        .trem_rate_hz = 6.9f, .trem_depth = 0.49f,
        .master_volume = 0.55f,
    },
    // 2 : Sawtooth Lead (mono)
    {
        .name = "Sawtooth Lead",
        .num_voices = 1,
        .osc1_wave = WAVE_SAW, .osc1_octave = 0, .osc1_level = 1.0f,
        .osc2_wave = WAVE_TRIANGLE, .osc2_octave = 1, .osc2_detune_cents = 0.0f, .osc2_level = 0.24f,
        .noise_level = 0.0f, .ring_mod_level = 0.45f,
        .glide_ms = 124.0f,
        .attack_ms = 2.0f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 5.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_BANDPASS,
        .filter_cutoff_hz = 8827.3f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f, .trem_depth = 0.0f,
        .master_volume = 0.55f,
    },
    // 3 : Bass #1 (mono)
    {
        .name = "Bass #1",
        .num_voices = 1,
        .osc1_wave = WAVE_SQUARE, .osc1_octave = -2, .osc1_level = 1.0f,
        .osc2_wave = WAVE_SAW, .osc2_octave = -1, .osc2_detune_cents = -0.5f, .osc2_level = 0.68f,
        .noise_level = 0.02f, .ring_mod_level = 0.0f,
        .glide_ms = 51.0f,
        .attack_ms = 41.1f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 224.1f,
        .filter_enabled = true, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 3651.3f, .filter_resonance = 0.57f, .filter_contour = 0.35f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 9.4f, .trem_depth = 0.0f,
        .master_volume = 0.55f,
    },
    // 4 : Organ (poly 4 voix)
    {
        .name = "Organ",
        .num_voices = 4,
        .osc1_wave = WAVE_SQUARE, .osc1_octave = 0, .osc1_level = 1.0f,
        .osc2_wave = WAVE_TRIANGLE, .osc2_octave = 0, .osc2_detune_cents = 0.0f, .osc2_level = 0.76f,
        .noise_level = 0.02f, .ring_mod_level = 0.43f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 5.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f, .trem_depth = 0.0f,
        .master_volume = 0.64f,
    },
    // 5 : Sine pad (poly 4 voix)
    {
        .name = "Sine pad",
        .num_voices = 4,
        .osc1_wave = WAVE_SINE, .osc1_octave = 0, .osc1_level = 1.0f,
        .osc2_wave = WAVE_SINE, .osc2_octave = 1, .osc2_detune_cents = 0.0f, .osc2_level = 0.5f,
        .noise_level = 0.0f, .ring_mod_level = 0.08f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 5.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_CHORUS,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.17f,
        .trem_rate_hz = 2.0f, .trem_depth = 0.0f,
        .master_volume = 0.8f,
    },
    // 6 : Triangle pad (poly 4 voix)
    {
        .name = "Triangle pad",
        .num_voices = 4,
        .osc1_wave = WAVE_TRIANGLE, .osc1_octave = 0, .osc1_level = 1.0f,
        .osc2_wave = WAVE_SINE, .osc2_octave = -2, .osc2_detune_cents = 24.5f, .osc2_level = 0.34f,
        .noise_level = 0.0f, .ring_mod_level = 0.0f,
        .glide_ms = 0.0f,
        .attack_ms = 2.0f, .decay_ms = 2.0f, .sustain_level = 1.0f, .release_ms = 5.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f, .trem_depth = 0.0f,
        .master_volume = 0.93f,
    },
    // 7 : Pad #1 (poly 4 voix)
    {
        .name = "Pad #1",
        .num_voices = 4,
        .osc1_wave = WAVE_SINE, .osc1_octave = 0, .osc1_level = 0.76f,
        .osc2_wave = WAVE_TRIANGLE, .osc2_octave = -1, .osc2_detune_cents = 0.0f, .osc2_level = 0.5f,
        .noise_level = 0.02f, .ring_mod_level = 0.46f,
        .glide_ms = 15.0f,
        .attack_ms = 22.7f, .decay_ms = 6.4f, .sustain_level = 1.0f, .release_ms = 130.0f,
        .filter_enabled = false, .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 12000.0f, .filter_resonance = 0.0f, .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f, .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f, .trem_depth = 0.0f,
        .master_volume = 0.72f,
    },
};
// END_FACTORY_PRESETS

static preset_t s_presets[PRESETS_COUNT];
static bool     s_presets_loaded = false;

static void ensure_presets_loaded(void)
{
    if (!s_presets_loaded) {
        memcpy(s_presets, FACTORY_PRESETS, sizeof(s_presets));
        s_presets_loaded = true;
    }
}

const preset_t *presets_get(uint8_t index)
{
    ensure_presets_loaded();
    return &s_presets[index % PRESETS_COUNT];
}

preset_t *presets_get_mutable(uint8_t index)
{
    ensure_presets_loaded();
    return &s_presets[index % PRESETS_COUNT];
}

uint8_t presets_count(void)
{
    return PRESETS_COUNT;
}
