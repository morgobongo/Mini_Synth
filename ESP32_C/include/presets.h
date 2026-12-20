#ifndef PRESETS_H
#define PRESETS_H

#include <stdbool.h>
#include <stdint.h>
#include "effects.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PRESETS_COUNT       8
#define PRESET_NAME_MAX_LEN 24

typedef enum {
    WAVE_SQUARE = 0,
    WAVE_SAW,
    WAVE_SINE,
    WAVE_TRIANGLE,
} waveform_t;

typedef struct {
    char          name[PRESET_NAME_MAX_LEN];
    uint8_t       num_voices;       // 1 = Mono, 4 = Poly

    // Oscillateur 1
    waveform_t    osc1_wave;
    int8_t        osc1_octave;      // -2..+2
    float         osc1_level;       // 0.0..1.0

    // Oscillateur 2
    waveform_t    osc2_wave;
    int8_t        osc2_octave;      // -2..+2
    float         osc2_detune_cents;// -50..+50 cents
    float         osc2_level;       // 0.0..1.0

    // Sources additionnelles
    float         noise_level;      // 0.0..1.0
    float         ring_mod_level;   // 0.0..1.0

    // Portamento et enveloppe ADSR
    float         glide_ms;
    float         attack_ms;
    float         decay_ms;
    float         sustain_level;    // 0.0..1.0
    float         release_ms;

    // Filtre RC simple
    bool          filter_enabled;
    filter_type_t filter_type;
    float         filter_cutoff_hz;
    float         filter_resonance; // 0.0..1.0
    float         filter_contour;   // 0.0..1.0

    // Modulation (Vibrato / Chorus / Trémolo)
    mod_type_t    mod_type;
    float         vib_rate_hz;
    float         vib_depth_semitones;
    float         trem_rate_hz;
    float         trem_depth;       // 0.0..1.0

    // Volume général
    float         master_volume;    // 0.0..1.0
} preset_t;

// Retourne le preset actif en RAM à l'index donné (0..PRESETS_COUNT-1).
const preset_t *presets_get(uint8_t index);

// Retourne un pointeur modifiable vers le preset en RAM (pour l'édition temps réel par USB).
preset_t *presets_get_mutable(uint8_t index);

// Retourne le nombre total de presets.
uint8_t presets_count(void);

#ifdef __cplusplus
}
#endif

#endif // PRESETS_H
