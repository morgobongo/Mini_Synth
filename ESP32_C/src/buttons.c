#include "buttons.h"

#include <string.h>
#include "driver/gpio.h"
#include "esp_timer.h"
#include "hardware_pins.h"

static bool debounce_update(button_debounce_t *btn, bool raw_pressed, int64_t now_us)
{
    bool prev_stable = btn->stable;

    if (raw_pressed != btn->last_raw) {
        btn->last_raw = raw_pressed;
        btn->last_change_us = now_us;
    } else if ((now_us - btn->last_change_us) >= BUTTONS_DEBOUNCE_US) {
        btn->stable = raw_pressed;
    }

    return (btn->stable != prev_stable);
}

esp_err_t buttons_init(buttons_t *btns)
{
    if (btns == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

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

uint32_t buttons_update(buttons_t *btns)
{
    if (btns == NULL) {
        return BUTTON_EVENT_NONE;
    }

    int64_t now_us = esp_timer_get_time();

    // Boutons-poussoirs actifs à l'état BAS
    bool raw_mode = (gpio_get_level(PIN_BUTTON_MODE) == 0);
    bool raw_octave = (gpio_get_level(PIN_BUTTON_OCTAVE) == 0);

    bool prev_mode = btns->mode.stable;
    bool prev_octave = btns->octave.stable;

    debounce_update(&btns->mode, raw_mode, now_us);
    debounce_update(&btns->octave, raw_octave, now_us);

    bool mode_now = btns->mode.stable;
    bool octave_now = btns->octave.stable;

    uint32_t events = BUTTON_EVENT_NONE;

    // Suivi du maintien simultané (Mode + Octave)
    if (mode_now && octave_now) {
        if (!btns->combo_active) {
            btns->combo_active = true;
            btns->combo_start_us = now_us;
        } else if (!btns->combo_fired &&
                   (now_us - btns->combo_start_us) >= BUTTONS_COMBO_HOLD_US) {
            btns->combo_fired = true;
            events |= BUTTON_EVENT_COMBO_HOLD;
        }
        return events;
    }

    // Attend le relâchement des deux boutons après un combo avant d'émettre un appui simple
    if (btns->combo_active || btns->combo_fired) {
        if (!mode_now && !octave_now) {
            btns->combo_active = false;
            btns->combo_fired = false;
        }
        return events;
    }

    // Déclenche les appuis simples au relâchement pour éviter un saut de preset/octave avant un combo
    if (prev_mode && !mode_now) {
        events |= BUTTON_EVENT_MODE_PRESS;
    }
    if (prev_octave && !octave_now) {
        events |= BUTTON_EVENT_OCTAVE_PRESS;
    }

    return events;
}

bool buttons_is_mode_held(const buttons_t *btns)
{
    return (btns != NULL) && btns->mode.stable;
}

bool buttons_is_octave_held(const buttons_t *btns)
{
    return (btns != NULL) && btns->octave.stable;
}
