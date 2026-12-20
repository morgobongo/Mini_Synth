#include "buttons.h"

#include <string.h>
#include "driver/gpio.h"
#include "hardware_pins.h"

static void update_debounce(bool raw_down, bool *stable_down, uint8_t *count)
{
    if (raw_down != *stable_down) {
        (*count)++;
        if (*count >= BUTTONS_DEBOUNCE_SCANS) {
            *stable_down = raw_down;
            *count = 0;
        }
    } else {
        *count = 0;
    }
}

esp_err_t buttons_init(buttons_t *btns)
{
    if (btns == NULL) return ESP_ERR_INVALID_ARG;
    memset(btns, 0, sizeof(*btns));

    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_BUTTON_MODE) | (1ULL << PIN_BUTTON_OCTAVE),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    return gpio_config(&cfg);
}

button_action_t buttons_update(buttons_t *btns)
{
    if (btns == NULL) return BTN_NONE;

    bool prev_mode = btns->mode_down;
    bool prev_octave = btns->octave_down;

    // Boutons actifs à l'état BAS
    bool raw_mode = (gpio_get_level(PIN_BUTTON_MODE) == 0);
    bool raw_octave = (gpio_get_level(PIN_BUTTON_OCTAVE) == 0);

    update_debounce(raw_mode, &btns->mode_down, &btns->mode_count);
    update_debounce(raw_octave, &btns->octave_down, &btns->octave_count);

    // Maintien simultané des deux boutons (Mode + Octave pendant 2 s)
    if (btns->mode_down && btns->octave_down) {
        btns->combo_active = true;
        if (!btns->combo_fired) {
            btns->combo_count++;
            if (btns->combo_count >= BUTTONS_COMBO_SCANS) {
                btns->combo_fired = true;
                return BTN_COMBO_HOLD;
            }
        }
        return BTN_NONE;
    }

    // Après un combo, attend que les deux boutons soient relâchés
    if (btns->combo_active) {
        if (!btns->mode_down && !btns->octave_down) {
            btns->combo_active = false;
            btns->combo_fired = false;
            btns->combo_count = 0;
        }
        return BTN_NONE;
    }

    // Déclenche les appuis simples au relâchement
    if (prev_mode && !btns->mode_down) {
        return BTN_MODE_PRESS;
    }
    if (prev_octave && !btns->octave_down) {
        return BTN_OCTAVE_PRESS;
    }

    return BTN_NONE;
}
