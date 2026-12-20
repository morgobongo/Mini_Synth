#ifndef BUTTONS_H
#define BUTTONS_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Nombre d'itérations (à 5 ms par tour) pour l'anti-rebond et le combo 2 s
#define BUTTONS_DEBOUNCE_SCANS  6    // 30 ms
#define BUTTONS_COMBO_SCANS     400  // 2,0 s

typedef enum {
    BTN_NONE = 0,
    BTN_MODE_PRESS,
    BTN_OCTAVE_PRESS,
    BTN_COMBO_HOLD,
} button_action_t;

typedef struct {
    bool     mode_down;
    bool     octave_down;
    uint8_t  mode_count;
    uint8_t  octave_count;
    uint16_t combo_count;
    bool     combo_active;
    bool     combo_fired;
} buttons_t;

// Initialise les boutons Mode et Octave en entrée avec pull-up interne.
esp_err_t buttons_init(buttons_t *btns);

// Lit les boutons (à appeler toutes les 5 ms) et retourne l'action détectée.
button_action_t buttons_update(buttons_t *btns);

#ifdef __cplusplus
}
#endif

#endif // BUTTONS_H
