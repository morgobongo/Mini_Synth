#ifndef PRESETS_H
#define PRESETS_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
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

    // Sources additionnelles du mixeur
    float         noise_level;      // 0.0..1.0
    float         ring_mod_level;   // 0.0..1.0

    // Portamento et enveloppe ADSR
    float         glide_ms;         // Temps de portamento en ms (mode mono)
    float         attack_ms;
    float         decay_ms;
    float         sustain_level;    // 0.0..1.0
    float         release_ms;

    // Filtre multimode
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

    // Volume général de sortie
    float         master_volume;    // 0.0..1.0
} preset_t;

// Initialise la mémoire NVS et charge les presets sauvegardés (repli sur les valeurs d'usine).
esp_err_t presets_init(void);

// Retourne un pointeur vers le preset en RAM à l'index donné (modulo PRESETS_COUNT).
const preset_t *presets_get(uint8_t index);

// Copie de façon thread-safe le preset à l'index donné dans *out.
void presets_get_copy(uint8_t index, preset_t *out);

// Retourne le nombre total de presets intégrés.
uint8_t presets_count(void);

// Met à jour un preset en RAM (avec bornage des paramètres) sans écrire en flash.
void presets_set(uint8_t index, const preset_t *preset);

// Sauvegarde un preset depuis la RAM vers la mémoire flash NVS.
esp_err_t presets_save(uint8_t index);

// Sauvegarde tous les presets depuis la RAM vers la mémoire flash NVS.
esp_err_t presets_save_all(void);

// Réinitialise un preset à sa valeur d'usine et supprime son entrée NVS.
esp_err_t presets_reset(uint8_t index);

// Réinitialise tous les presets aux valeurs d'usine et efface leurs entrées NVS.
esp_err_t presets_reset_all(void);

// Borne tous les paramètres d'un preset dans des plages valides.
void presets_clamp(preset_t *preset);

#ifdef __cplusplus
}
#endif

#endif // PRESETS_H
