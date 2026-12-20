#ifndef SERIAL_CTRL_H
#define SERIAL_CTRL_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    // Appelé quand le PC sélectionne un preset (0..PRESETS_COUNT-1)
    void (*on_select_preset)(uint8_t index);
    // Appelé quand le PC modifie en temps réel un preset déjà chargé en RAM
    void (*on_update_preset)(uint8_t index);
    // Appelé quand le PC change l'octave (1..6)
    void (*on_set_octave)(int8_t octave);
    // Appelé pour jouer ou relâcher une note depuis l'éditeur (touche 0..16)
    void (*on_note_on)(uint8_t key);
    void (*on_note_off)(uint8_t key);
    void (*on_all_notes_off)(void);
    // Fournit l'état courant du contrôleur (preset actif, octave, mode alternatif)
    void (*get_state)(uint8_t *active_preset, int8_t *octave, bool *alt_mode);
} serial_ctrl_callbacks_t;

// Initialise le pilote RX sur UART0 et enregistre les callbacks du contrôleur.
esp_err_t serial_ctrl_init(const serial_ctrl_callbacks_t *callbacks);

// Lit les commandes série disponibles sans bloquer et exécute chaque ligne complète.
void serial_ctrl_poll(void);

// Envoie un événement d'état vers l'éditeur PC lors d'un changement physique sur le synthé.
void serial_ctrl_notify_state(uint8_t active_preset, int8_t octave, bool alt_mode);

#ifdef __cplusplus
}
#endif

#endif // SERIAL_CTRL_H
