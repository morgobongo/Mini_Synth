#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Délais anti-rebond et maintien combiné en microsecondes
#define BUTTONS_DEBOUNCE_US     30000    // 30 ms
#define BUTTONS_COMBO_HOLD_US   2000000  // 2,0 s (Mode + Octave maintenus ensemble)

// Drapeaux d'événements retournés par buttons_update()
#define BUTTON_EVENT_NONE           (0U)
#define BUTTON_EVENT_MODE_PRESS     (1U << 0)
#define BUTTON_EVENT_OCTAVE_PRESS   (1U << 1)
#define BUTTON_EVENT_COMBO_HOLD     (1U << 2)

typedef struct {
    bool    stable;
    bool    last_raw;
    int64_t last_change_us;
} button_debounce_t;

typedef struct {
    button_debounce_t mode;
    button_debounce_t octave;
    bool    combo_active;
    bool    combo_fired;
    int64_t combo_start_us;
} buttons_t;

// Initialise les boutons Mode (GPIO 33) et Octave (GPIO 15) en entrée avec pull-up.
esp_err_t buttons_init(buttons_t *btns);

// Lit les boutons avec anti-rebond et retourne un masque de drapeaux BUTTON_EVENT_*.
// Un appui court se déclenche au relâchement hors combo ; le combo se déclenche après BUTTONS_COMBO_HOLD_US.
uint32_t buttons_update(buttons_t *btns);

// Retourne true si le bouton Mode est actuellement maintenu (après anti-rebond).
bool buttons_is_mode_held(const buttons_t *btns);

// Retourne true si le bouton Octave est actuellement maintenu (après anti-rebond).
bool buttons_is_octave_held(const buttons_t *btns);

#ifdef __cplusplus
}
#endif

#endif // BUTTONS_H
