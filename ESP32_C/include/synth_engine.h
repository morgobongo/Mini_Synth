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

#define SYNTH_MAX_VOICES    4
#define SYNTH_NUM_KEYS      17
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
    float        level;         // Amplitude courante de l'enveloppe [0.0..1.0]
    float        attack_step;
    float        decay_step;
    float        sustain_level;
    float        release_step;
} adsr_t;

typedef struct {
    bool     gate;
    int8_t   key;               // 0..16, ou -1 si libre
    uint32_t age;               // Horodatage croissant pour le vol de voix
    float    current_freq;
    float    target_freq;
    float    osc1_phase;        // [0.0, 1.0)
    float    osc2_phase;        // [0.0, 1.0)
    adsr_t   env;
} synth_voice_t;

typedef struct {
    float           sample_rate;
    preset_t        active_preset; // Copie locale isolée pour le rendu temps réel
    const preset_t *preset;
    int8_t          octave;     // Typiquement 2, 3 ou 4

    // Multiplicateurs de fréquence précalculés pour le preset actif
    float           osc1_mult;
    float           osc2_mult;
    float           glide_coeff;

    // Pool de voix et pile de priorité à la dernière note (mode mono)
    synth_voice_t   voices[SYNTH_MAX_VOICES];
    uint32_t        voice_age_counter;
    uint8_t         mono_stack[SYNTH_NUM_KEYS];
    uint8_t         mono_stack_len;

    // LFSR de bruit blanc et bloc d'effets (modulation + filtre)
    uint16_t        noise_lfsr;
    float           last_env_peak;
    effects_t       effects;
} synth_engine_t;

// Initialise le moteur de synthèse avec la fréquence d'échantillonnage et le preset 0.
void synth_engine_init(synth_engine_t *synth, float sample_rate);

// Charge un preset complet et met à jour oscillateurs, enveloppes, portamento et effets.
void synth_engine_load_preset(synth_engine_t *synth, const preset_t *preset);

// Met à jour les paramètres du preset actif à chaud sans couper les notes tenues.
void synth_engine_update_preset(synth_engine_t *synth, const preset_t *preset);

// Définit l'octave du clavier (bornée entre 1 et 6).
void synth_engine_set_octave(synth_engine_t *synth, int8_t octave);

// Déclenche une note (index de touche 0..16).
void synth_engine_note_on(synth_engine_t *synth, uint8_t key);

// Relâche une note (index de touche 0..16).
void synth_engine_note_off(synth_engine_t *synth, uint8_t key);

// Relâche toutes les notes en cours.
void synth_engine_all_notes_off(synth_engine_t *synth);

// Génère un bloc d'échantillons audio 8 bits non signés [0..255] centrés à 128
// pour le DAC 8 bits interne de l'ESP32.
void synth_engine_render_u8(synth_engine_t *synth, uint8_t *out_buf, size_t num_samples);

#ifdef __cplusplus
}
#endif

#endif // SYNTH_ENGINE_H
