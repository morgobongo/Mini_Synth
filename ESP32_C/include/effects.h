#ifndef EFFECTS_H
#define EFFECTS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MOD_TYPE_NONE = 0,
    MOD_TYPE_VIBRATO,   // Module la hauteur d'Osc 1 et Osc 2 ensemble
    MOD_TYPE_CHORUS,    // Module la hauteur d'Osc 2 par rapport à Osc 1
    MOD_TYPE_TREMOLO,   // Module l'amplitude de sortie
} mod_type_t;

typedef enum {
    FILTER_TYPE_LOWPASS = 0,
    FILTER_TYPE_BANDPASS,
    FILTER_TYPE_HIGHPASS,
    FILTER_TYPE_ACID,
} filter_type_t;

typedef struct {
    float phase;        // Phase normalisée [0.0, 1.0)
    float freq_hz;
} lfo_t;

typedef struct {
    filter_type_t type;
    float g;
    float k;
    float a1;
    float a2;
    float a3;
    float ic1eq;
    float ic2eq;
} svf_filter_t;

typedef struct {
    float sample_rate;

    // Modulation (Vibrato / Chorus / Trémolo)
    mod_type_t mod_type;
    lfo_t vibrato_lfo;
    lfo_t tremolo_lfo;
    float vibrato_depth_semitones;  // Écart de hauteur max en demi-tons (ex. 0.0..1.0)
    float tremolo_depth;            // Profondeur de modulation d'amplitude (0.0..1.0)

    // Valeurs de modulation mises en cache par bloc
    float osc1_pitch_mult;
    float osc2_pitch_mult;
    float tremolo_gain;

    // Filtre à variables d'état (SVF) multimode optionnel
    bool filter_enabled;
    filter_type_t filter_type;
    float filter_cutoff_hz;
    float filter_resonance;         // 0.0..1.0
    float filter_contour;           // Quantité de balayage par l'enveloppe (0.0..1.0)
    svf_filter_t svf;
} effects_t;

// Initialise le module d'effets pour une fréquence d'échantillonnage donnée.
void effects_init(effects_t *fx, float sample_rate);

// Réinitialise les phases des LFO et l'état du filtre (lors d'un changement de preset).
void effects_reset(effects_t *fx);

// Configure les paramètres de vibrato, chorus et trémolo.
void effects_set_modulation(effects_t *fx,
                            mod_type_t type,
                            float vib_rate_hz,
                            float vib_depth_semitones,
                            float trem_rate_hz,
                            float trem_depth);

// Configure le filtre SVF multimode.
void effects_set_filter(effects_t *fx,
                        bool enabled,
                        filter_type_t type,
                        float cutoff_hz,
                        float resonance,
                        float contour);

// Fait avancer les LFO et met à jour les coefficients du filtre une fois par bloc audio.
// env_peak : pic d'enveloppe [0.0..1.0] des voix actives (pour le contour du filtre).
void effects_update_block(effects_t *fx, uint32_t num_samples, float env_peak);

// Multiplicateur de hauteur à appliquer à l'oscillateur 1 pour le bloc courant.
static inline float effects_get_osc1_pitch_mult(const effects_t *fx)
{
    return fx->osc1_pitch_mult;
}

// Multiplicateur de hauteur à appliquer à l'oscillateur 2 pour le bloc courant.
static inline float effects_get_osc2_pitch_mult(const effects_t *fx)
{
    return fx->osc2_pitch_mult;
}

// Applique les effets post-mixage (trémolo + filtre SVF optionnel) sur un échantillon [-1.0..1.0].
float effects_process_sample(effects_t *fx, float sample);

#ifdef __cplusplus
}
#endif

#endif // EFFECTS_H
