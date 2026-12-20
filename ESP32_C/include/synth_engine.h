#ifndef SYNTH_ENGINE_H
#define SYNTH_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "effects.h"
#include "presets.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SYNTH_MAX_VOICES     4
#define SYNTH_NUM_KEYS       17
#define SYNTH_DEFAULT_OCTAVE 3

typedef enum {
    ENV_IDLE = 0,
    ENV_ATTACK,
    ENV_DECAY,
    ENV_SUSTAIN,
    ENV_RELEASE,
} adsr_state_t;

typedef struct {
    adsr_state_t state;
    float        level;         // Amplitude courante [0.0..1.0]
    float        attack_step;
    float        decay_step;
    float        sustain_level;
    float        release_step;
} adsr_t;

typedef struct {
    bool   gate;
    int8_t key;                 // Touche 0..16, ou -1 si libre
    float  current_freq;
    float  target_freq;
    float  osc1_phase;          // [0.0, 1.0)
    float  osc2_phase;          // [0.0, 1.0)
    adsr_t env;
} synth_voice_t;

typedef struct {
    float           sample_rate;
    const preset_t *preset;
    int8_t          octave;     // 1..6 (typiquement 2, 3 ou 4)

    float           osc1_mult;
    float           osc2_mult;
    float           glide_coeff;

    synth_voice_t   voices[SYNTH_MAX_VOICES];
    uint8_t         next_voice; // Index tournant pour remplacer une voix en mode poly

    float           last_env_peak;
    effects_t       effects;
} synth_engine_t;

// Initialise le moteur de synthèse avec la fréquence d'échantillonnage et le preset 0.
void synth_engine_init(synth_engine_t *synth, float sample_rate);

// Charge un preset et configure oscillateurs, enveloppes, portamento et effets.
void synth_engine_load_preset(synth_engine_t *synth, const preset_t *preset);

// Change l'octave du clavier (bornée entre 1 et 6).
void synth_engine_set_octave(synth_engine_t *synth, int8_t octave);

// Déclenche une note (touche 0..16).
void synth_engine_note_on(synth_engine_t *synth, uint8_t key);

// Relâche une note (touche 0..16).
void synth_engine_note_off(synth_engine_t *synth, uint8_t key);

// Coupe toutes les notes en cours.
void synth_engine_all_notes_off(synth_engine_t *synth);

// Génère un bloc d'échantillons 8 bits [0..255] centrés à 128 pour le DAC ESP32.
void synth_engine_render_u8(synth_engine_t *synth, uint8_t *out_buf, size_t num_samples);

#ifdef __cplusplus
}
#endif

#endif // SYNTH_ENGINE_H
