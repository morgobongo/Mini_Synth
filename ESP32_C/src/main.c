#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "nvs_flash.h"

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
#define BLE_MIDI_CHANNEL        0       // Canal MIDI 1
#define BLE_MIDI_VELOCITY       100
#define CONTROL_SCAN_MS         5
#define MIDI_BLINK_SCANS        60      // 60 x 5 ms = 300 ms
#define EVENT_QUEUE_LEN         64

// Événements envoyés de la tâche contrôle (Cœur 0) vers la tâche audio (Cœur 1)
typedef enum {
    EV_NOTE_ON = 0,
    EV_NOTE_OFF,
    EV_SET_PRESET,
    EV_SET_OCTAVE,
    EV_ALL_NOTES_OFF,
} synth_event_type_t;

typedef struct {
    synth_event_type_t type;
    int8_t             value;
} synth_event_t;

static QueueHandle_t s_event_queue = NULL;
static int8_t s_midi_notes[KEY_MATRIX_NUM_KEYS];

static void send_event(synth_event_type_t type, int8_t value)
{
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

static void midi_release_all(void)
{
    for (uint8_t k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
        if (s_midi_notes[k] >= 0) {
            ble_midi_send_note_off(BLE_MIDI_CHANNEL, (uint8_t)s_midi_notes[k], 0);
            s_midi_notes[k] = -1;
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
// CŒUR 1 — SYNTHÈSE AUDIO TEMPS RÉEL
// ---------------------------------------------------------------------------
static void audio_task(void *arg)
{
    (void)arg;

    static synth_engine_t synth;
    static uint8_t audio_buf[AUDIO_BLOCK_SAMPLES];

    synth_engine_init(&synth, (float)AUDIO_SAMPLE_RATE_HZ);
    ESP_ERROR_CHECK(audio_out_init(AUDIO_SAMPLE_RATE_HZ, AUDIO_BLOCK_SAMPLES));

    while (1) {
        synth_event_t ev;
        while (xQueueReceive(s_event_queue, &ev, 0) == pdTRUE) {
            if (ev.type == EV_NOTE_ON) {
                synth_engine_note_on(&synth, (uint8_t)ev.value);
            } else if (ev.type == EV_NOTE_OFF) {
                synth_engine_note_off(&synth, (uint8_t)ev.value);
            } else if (ev.type == EV_SET_PRESET) {
                synth_engine_load_preset(&synth, presets_get((uint8_t)ev.value));
            } else if (ev.type == EV_SET_OCTAVE) {
                synth_engine_set_octave(&synth, ev.value);
            } else if (ev.type == EV_ALL_NOTES_OFF) {
                synth_engine_all_notes_off(&synth);
            }
        }

        synth_engine_render_u8(&synth, audio_buf, AUDIO_BLOCK_SAMPLES);
        audio_out_write_u8(audio_buf, AUDIO_BLOCK_SAMPLES);
    }
}

// ---------------------------------------------------------------------------
// CŒUR 0 — CLAVIER, BOUTONS ET MODE BLE-MIDI
// ---------------------------------------------------------------------------
static void control_task(void *arg)
{
    (void)arg;

    key_matrix_t matrix;
    buttons_t buttons;

    for (uint8_t k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
        s_midi_notes[k] = -1;
    }

    ESP_ERROR_CHECK(key_matrix_init(&matrix));
    ESP_ERROR_CHECK(buttons_init(&buttons));
    ESP_ERROR_CHECK(serial_ctrl_init());

    uint8_t preset_index = 0;
    int8_t octave = SYNTH_DEFAULT_OCTAVE;
    bool midi_mode = false;
    int blink_counter = 0;
    bool led_state = false;

    ESP_LOGI(TAG, "Control ready | Preset 0: %s | Octave: %d",
             presets_get(preset_index)->name, (int)octave);

    while (1) {
        // 1. Lecture des 17 touches
        key_matrix_scan(&matrix);

        for (uint8_t k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
            if (key_matrix_just_pressed(&matrix, k)) {
                if (midi_mode) {
                    uint8_t note = key_to_midi_note(k, octave);
                    s_midi_notes[k] = (int8_t)note;
                    ble_midi_send_note_on(BLE_MIDI_CHANNEL, note, BLE_MIDI_VELOCITY);
                } else {
                    send_event(EV_NOTE_ON, (int8_t)k);
                }
            }

            if (key_matrix_just_released(&matrix, k)) {
                if (midi_mode) {
                    if (s_midi_notes[k] >= 0) {
                        ble_midi_send_note_off(BLE_MIDI_CHANNEL, (uint8_t)s_midi_notes[k], 0);
                        s_midi_notes[k] = -1;
                    }
                } else {
                    send_event(EV_NOTE_OFF, (int8_t)k);
                }
            }
        }

        // 2. Lecture des boutons Mode et Octave
        button_action_t action = buttons_update(&buttons);

        if (action == BTN_COMBO_HOLD) {
            midi_mode = !midi_mode;
            send_event(EV_ALL_NOTES_OFF, 0);
            midi_release_all();
            if (!midi_mode) {
                gpio_set_level(PIN_LED_BUILTIN, 0);
            }
            ESP_LOGI(TAG, "BLE-MIDI mode: %s", midi_mode ? "ON" : "OFF");
        } else if (action == BTN_MODE_PRESS) {
            if (midi_mode) {
                midi_release_all();
                ESP_LOGI(TAG, "BLE-MIDI Panic");
            } else {
                preset_index = (uint8_t)((preset_index + 1U) % presets_count());
                octave = SYNTH_DEFAULT_OCTAVE;
                send_event(EV_SET_PRESET, (int8_t)preset_index);
                send_event(EV_SET_OCTAVE, octave);
                ESP_LOGI(TAG, "Preset %u: %s", (unsigned)preset_index, presets_get(preset_index)->name);
            }
        } else if (action == BTN_OCTAVE_PRESS) {
            if (midi_mode) {
                midi_release_all();
                octave = (octave >= 4 || octave < 1) ? 1 : (int8_t)(octave + 1);
            } else {
                if (octave == 3) octave = 2;
                else if (octave == 2) octave = 4;
                else octave = 3;
                send_event(EV_SET_OCTAVE, octave);
            }
            ESP_LOGI(TAG, "Octave: %d", (int)octave);
        }

        // 3. LED d'état en mode BLE-MIDI (fixe si connecté, clignotante en attente)
        if (midi_mode) {
            if (ble_midi_is_connected()) {
                gpio_set_level(PIN_LED_BUILTIN, 1);
            } else {
                blink_counter++;
                if (blink_counter >= MIDI_BLINK_SCANS) {
                    blink_counter = 0;
                    led_state = !led_state;
                    gpio_set_level(PIN_LED_BUILTIN, led_state ? 1 : 0);
                }
            }
        }

        // 4. Lecture des commandes série USB (édition en direct depuis l'éditeur PC)
        serial_cmd_t cmd;
        while (serial_ctrl_read_cmd(&cmd)) {
            if (cmd.type == SER_CMD_PARAM_UPDATED) {
                if ((uint8_t)cmd.value == preset_index) {
                    send_event(EV_SET_PRESET, (int8_t)preset_index);
                }
            } else if (cmd.type == SER_CMD_SELECT) {
                preset_index = (uint8_t)cmd.value;
                send_event(EV_SET_PRESET, (int8_t)preset_index);
            } else if (cmd.type == SER_CMD_OCTAVE) {
                octave = cmd.value;
                send_event(EV_SET_OCTAVE, octave);
            } else if (cmd.type == SER_CMD_NOTE_ON) {
                send_event(EV_NOTE_ON, cmd.value);
            } else if (cmd.type == SER_CMD_NOTE_OFF) {
                send_event(EV_NOTE_OFF, cmd.value);
            } else if (cmd.type == SER_CMD_PANIC) {
                send_event(EV_ALL_NOTES_OFF, 0);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(CONTROL_SCAN_MS));
    }
}

// ---------------------------------------------------------------------------
// POINT D'ENTRÉE
// ---------------------------------------------------------------------------
void app_main(void)
{
    ESP_LOGI(TAG, "Synth ESP32-C booting...");
    led_init_and_blink();

    // Initialise la partition NVS (requise par la pile Bluetooth NimBLE)
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    ble_midi_init(BLE_MIDI_DEVICE_NAME);

    s_event_queue = xQueueCreate(EVENT_QUEUE_LEN, sizeof(synth_event_t));
    configASSERT(s_event_queue != NULL);

    xTaskCreatePinnedToCore(audio_task,   "audio_task",   4096, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(control_task, "control_task", 4096, NULL, 3, NULL, 0);
}
