#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "audio_out.h"
#include "ble_midi.h"
#include "buttons.h"
#include "hardware_pins.h"
#include "key_matrix.h"
#include "presets.h"
#include "serial_ctrl.h"
#include "synth_engine.h"

static const char *TAG = "synth";

#define BLE_MIDI_DEVICE_NAME    "ESP32 Synth"
#define BLE_MIDI_CHANNEL        0       // Canal MIDI 1 (indexé 0..15)
#define BLE_MIDI_VELOCITY       100
#define MIDI_LED_BLINK_US       300000  // Clignotement 300 ms en attente de connexion BLE

// ---------------------------------------------------------------------------
// FILE D'ÉVÉNEMENTS INTER-TÂCHES (Cœur 0 Contrôle -> Cœur 1 Audio)
// ---------------------------------------------------------------------------
typedef enum {
    SYNTH_EVENT_NOTE_ON = 0,
    SYNTH_EVENT_NOTE_OFF,
    SYNTH_EVENT_SET_PRESET,
    SYNTH_EVENT_UPDATE_PRESET,
    SYNTH_EVENT_SET_OCTAVE,
    SYNTH_EVENT_ALL_NOTES_OFF,
} synth_event_type_t;

typedef struct {
    synth_event_type_t type;
    int8_t             value;   // Touche (0..16), index de preset ou octave
} synth_event_t;

#define EVENT_QUEUE_LEN     64
#define CONTROL_SCAN_MS     5

static QueueHandle_t s_event_queue = NULL;

// État du contrôleur (accédé uniquement depuis Cœur 0 / control_task)
static uint8_t s_preset_index = 0;
static int8_t  s_octave = SYNTH_DEFAULT_OCTAVE;
static bool    s_alt_mode = false; // true = mode clavier BLE-MIDI (synthé interne muet)
static int8_t  s_midi_active_notes[KEY_MATRIX_NUM_KEYS];

static void send_event(synth_event_type_t type, int8_t value)
{
    if (s_event_queue == NULL) return;
    synth_event_t ev = { .type = type, .value = value };
    xQueueSend(s_event_queue, &ev, 0);
}

static uint8_t key_to_midi_note(uint8_t key, int8_t octave)
{
    int note = 60 + (int)key + ((int)octave - 2) * 12;
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    return (uint8_t)note;
}

static void midi_release_all_held(void)
{
    for (uint8_t k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
        if (s_midi_active_notes[k] >= 0) {
            ble_midi_send_note_off(BLE_MIDI_CHANNEL, (uint8_t)s_midi_active_notes[k], 0);
            s_midi_active_notes[k] = -1;
        }
    }
    ble_midi_send_all_notes_off(BLE_MIDI_CHANNEL);
}

static void led_init_and_blink(void)
{
    gpio_config_t led_cfg = {
        .pin_bit_mask = (1ULL << PIN_LED_BUILTIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&led_cfg);

    for (int i = 0; i < 2; i++) {
        gpio_set_level(PIN_LED_BUILTIN, 1);
        vTaskDelay(pdMS_TO_TICKS(120));
        gpio_set_level(PIN_LED_BUILTIN, 0);
        vTaskDelay(pdMS_TO_TICKS(120));
    }
}

// ---------------------------------------------------------------------------
// CALLBACKS DU CONTRÔLE SÉRIE USB (exécutés dans control_task sur Cœur 0)
// ---------------------------------------------------------------------------
static void serial_on_select_preset(uint8_t index)
{
    s_preset_index = index % presets_count();
    send_event(SYNTH_EVENT_SET_PRESET, (int8_t)s_preset_index);
    serial_ctrl_notify_state(s_preset_index, s_octave, s_alt_mode);
}

static void serial_on_update_preset(uint8_t index)
{
    // Applique immédiatement sur le moteur audio si c'est le preset actif
    if ((index % presets_count()) == s_preset_index) {
        send_event(SYNTH_EVENT_UPDATE_PRESET, (int8_t)s_preset_index);
    }
}

static void serial_on_set_octave(int8_t octave)
{
    if (octave < 1) octave = 1;
    if (octave > 6) octave = 6;
    if (s_alt_mode) {
        midi_release_all_held();
    }
    s_octave = octave;
    send_event(SYNTH_EVENT_SET_OCTAVE, s_octave);
    serial_ctrl_notify_state(s_preset_index, s_octave, s_alt_mode);
}

static void serial_on_note_on(uint8_t key)
{
    send_event(SYNTH_EVENT_NOTE_ON, (int8_t)key);
}

static void serial_on_note_off(uint8_t key)
{
    send_event(SYNTH_EVENT_NOTE_OFF, (int8_t)key);
}

static void serial_on_all_notes_off(void)
{
    send_event(SYNTH_EVENT_ALL_NOTES_OFF, 0);
    midi_release_all_held();
}

static void serial_get_state(uint8_t *active_preset, int8_t *octave, bool *alt_mode)
{
    if (active_preset != NULL) *active_preset = s_preset_index;
    if (octave != NULL) *octave = s_octave;
    if (alt_mode != NULL) *alt_mode = s_alt_mode;
}

// ---------------------------------------------------------------------------
// CŒUR 1 — TÂCHE DE SYNTHÈSE AUDIO TEMPS RÉEL (haute priorité)
// ---------------------------------------------------------------------------
static void audio_task(void *arg)
{
    (void)arg;

    static synth_engine_t synth;
    static uint8_t audio_buf[AUDIO_BLOCK_SAMPLES];

    synth_engine_init(&synth, (float)AUDIO_SAMPLE_RATE_HZ);
    ESP_ERROR_CHECK(audio_out_init(AUDIO_SAMPLE_RATE_HZ, AUDIO_BLOCK_SAMPLES));

    while (1) {
        // Vide tous les événements en attente sans bloquer le rendu audio
        synth_event_t ev;
        while (xQueueReceive(s_event_queue, &ev, 0) == pdTRUE) {
            preset_t tmp_preset;
            switch (ev.type) {
                case SYNTH_EVENT_NOTE_ON:
                    synth_engine_note_on(&synth, (uint8_t)ev.value);
                    break;
                case SYNTH_EVENT_NOTE_OFF:
                    synth_engine_note_off(&synth, (uint8_t)ev.value);
                    break;
                case SYNTH_EVENT_SET_PRESET:
                    presets_get_copy((uint8_t)ev.value, &tmp_preset);
                    synth_engine_load_preset(&synth, &tmp_preset);
                    break;
                case SYNTH_EVENT_UPDATE_PRESET:
                    presets_get_copy((uint8_t)ev.value, &tmp_preset);
                    synth_engine_update_preset(&synth, &tmp_preset);
                    break;
                case SYNTH_EVENT_SET_OCTAVE:
                    synth_engine_set_octave(&synth, ev.value);
                    break;
                case SYNTH_EVENT_ALL_NOTES_OFF:
                    synth_engine_all_notes_off(&synth);
                    break;
                default:
                    break;
            }
        }

        synth_engine_render_u8(&synth, audio_buf, AUDIO_BLOCK_SAMPLES);
        audio_out_write_u8(audio_buf, AUDIO_BLOCK_SAMPLES);
    }
}

// ---------------------------------------------------------------------------
// CŒUR 0 — TÂCHE ENTRÉES ET CONTRÔLE (matrice clavier + boutons + série + BLE)
// ---------------------------------------------------------------------------
static void control_task(void *arg)
{
    (void)arg;

    key_matrix_t matrix;
    buttons_t buttons;

    for (uint8_t k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
        s_midi_active_notes[k] = -1;
    }

    ESP_ERROR_CHECK(key_matrix_init(&matrix));
    ESP_ERROR_CHECK(buttons_init(&buttons));

    const serial_ctrl_callbacks_t serial_cb = {
        .on_select_preset = serial_on_select_preset,
        .on_update_preset = serial_on_update_preset,
        .on_set_octave    = serial_on_set_octave,
        .on_note_on       = serial_on_note_on,
        .on_note_off      = serial_on_note_off,
        .on_all_notes_off = serial_on_all_notes_off,
        .get_state        = serial_get_state,
    };
    ESP_ERROR_CHECK(serial_ctrl_init(&serial_cb));

    ESP_LOGI(TAG, "Control ready | Preset 0: %s | Octave: %d",
             presets_get(s_preset_index)->name, (int)s_octave);

    const TickType_t scan_ticks = (pdMS_TO_TICKS(CONTROL_SCAN_MS) > 0)
                                      ? pdMS_TO_TICKS(CONTROL_SCAN_MS)
                                      : 1;

    int64_t last_blink_us = 0;
    bool led_blink_state = false;

    while (1) {
        // 1. Balayage de la matrice clavier 4x5
        key_matrix_scan(&matrix);

        uint32_t pressed = key_matrix_get_just_pressed(&matrix);
        uint32_t released = key_matrix_get_just_released(&matrix);

        for (uint8_t k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
            uint32_t bit = (1UL << k);
            if (pressed & bit) {
                if (s_alt_mode) {
                    // En mode BLE-MIDI, envoie la note vers Logic Pro / macOS
                    uint8_t note = key_to_midi_note(k, s_octave);
                    s_midi_active_notes[k] = (int8_t)note;
                    ble_midi_send_note_on(BLE_MIDI_CHANNEL, note, BLE_MIDI_VELOCITY);
                } else {
                    send_event(SYNTH_EVENT_NOTE_ON, (int8_t)k);
                }
            }
            if (released & bit) {
                if (s_alt_mode) {
                    if (s_midi_active_notes[k] >= 0) {
                        ble_midi_send_note_off(BLE_MIDI_CHANNEL,
                                               (uint8_t)s_midi_active_notes[k], 0);
                        s_midi_active_notes[k] = -1;
                    }
                } else {
                    send_event(SYNTH_EVENT_NOTE_OFF, (int8_t)k);
                }
            }
        }

        // 2. Lecture des boutons Mode et Octave
        uint32_t btn_events = buttons_update(&buttons);

        if (btn_events & BUTTON_EVENT_COMBO_HOLD) {
            s_alt_mode = !s_alt_mode;
            send_event(SYNTH_EVENT_ALL_NOTES_OFF, 0);
            midi_release_all_held();
            if (!s_alt_mode) {
                gpio_set_level(PIN_LED_BUILTIN, 0);
            }
            serial_ctrl_notify_state(s_preset_index, s_octave, s_alt_mode);
            ESP_LOGI(TAG, "Combo hold (Mode+Octave 2s) -> BLE-MIDI mode %s",
                     s_alt_mode ? "ON" : "OFF");
        }

        if (btn_events & BUTTON_EVENT_MODE_PRESS) {
            if (s_alt_mode) {
                // En mode BLE-MIDI, le bouton Mode coupe toutes les notes (MIDI Panic)
                midi_release_all_held();
                ESP_LOGI(TAG, "BLE-MIDI Panic (All Notes Off)");
            } else {
                s_preset_index = (uint8_t)((s_preset_index + 1U) % presets_count());
                s_octave = SYNTH_DEFAULT_OCTAVE;
                send_event(SYNTH_EVENT_SET_PRESET, (int8_t)s_preset_index);
                send_event(SYNTH_EVENT_SET_OCTAVE, s_octave);
                serial_ctrl_notify_state(s_preset_index, s_octave, s_alt_mode);
                ESP_LOGI(TAG, "Preset %u: %s (octave reset to %d)",
                         (unsigned)s_preset_index, presets_get(s_preset_index)->name, (int)s_octave);
            }
        }

        if (btn_events & BUTTON_EVENT_OCTAVE_PRESS) {
            if (s_alt_mode) {
                // Relâche les notes MIDI tenues avant de changer d'octave (cycle 1 -> 2 -> 3 -> 4)
                midi_release_all_held();
                s_octave = (s_octave >= 4 || s_octave < 1) ? 1 : (int8_t)(s_octave + 1);
            } else {
                // Cycle d'octaves synthé : 3 -> 2 -> 4 -> 3
                if (s_octave == 3) {
                    s_octave = 2;
                } else if (s_octave == 2) {
                    s_octave = 4;
                } else {
                    s_octave = 3;
                }
                send_event(SYNTH_EVENT_SET_OCTAVE, s_octave);
            }
            serial_ctrl_notify_state(s_preset_index, s_octave, s_alt_mode);
            ESP_LOGI(TAG, "Octave: %d (%s)", (int)s_octave, s_alt_mode ? "BLE-MIDI" : "Synth");
        }

        // 3. LED d'état en mode BLE-MIDI : fixe si connecté, clignotante en attente
        if (s_alt_mode) {
            if (ble_midi_is_connected()) {
                gpio_set_level(PIN_LED_BUILTIN, 1);
            } else {
                int64_t now_us = esp_timer_get_time();
                if ((now_us - last_blink_us) >= MIDI_LED_BLINK_US) {
                    last_blink_us = now_us;
                    led_blink_state = !led_blink_state;
                    gpio_set_level(PIN_LED_BUILTIN, led_blink_state ? 1 : 0);
                }
            }
        }

        // 4. Traitement des commandes série USB de l'éditeur PC
        serial_ctrl_poll();

        vTaskDelay(scan_ticks);
    }
}

// ---------------------------------------------------------------------------
// POINT D'ENTRÉE
// ---------------------------------------------------------------------------
void app_main(void)
{
    ESP_LOGI(TAG, "Synth ESP32-C booting...");
    led_init_and_blink();

    // Charge les presets sauvegardés en flash NVS (initialise NVS avant le BLE)
    presets_init();

    // Démarre la pile BLE-MIDI NimBLE (épinglée sur le Cœur 0)
    ble_midi_init(BLE_MIDI_DEVICE_NAME);

    s_event_queue = xQueueCreate(EVENT_QUEUE_LEN, sizeof(synth_event_t));
    configASSERT(s_event_queue != NULL);

    // Épingle le moteur audio sur le Cœur 1 (haute priorité) et les entrées sur le Cœur 0
    xTaskCreatePinnedToCore(audio_task,   "audio_task",   4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(control_task, "control_task", 6144, NULL, 3, NULL, 0);
}
