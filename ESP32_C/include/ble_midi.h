#ifndef BLE_MIDI_H
#define BLE_MIDI_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// Initialise la pile BLE NimBLE et démarre la publicité du service BLE-MIDI.
// Doit être appelé après nvs_flash_init() (ex. après presets_init()).
esp_err_t ble_midi_init(const char *device_name);

// Retourne true si un hôte (ex. macOS / Logic Pro) est connecté et abonné aux notifications MIDI.
bool ble_midi_is_connected(void);

// Envoie un message MIDI Note On (canal 1..16 -> 0..15, note 0..127, vélocité 1..127).
esp_err_t ble_midi_send_note_on(uint8_t channel, uint8_t note, uint8_t velocity);

// Envoie un message MIDI Note Off (canal 0..15, note 0..127, vélocité 0..127).
esp_err_t ble_midi_send_note_off(uint8_t channel, uint8_t note, uint8_t velocity);

// Envoie un Control Change MIDI (ex. CC 123 = All Notes Off).
esp_err_t ble_midi_send_cc(uint8_t channel, uint8_t controller, uint8_t value);

// Envoie All Notes Off (CC 123 = 0) sur le canal spécifié.
esp_err_t ble_midi_send_all_notes_off(uint8_t channel);

#ifdef __cplusplus
}
#endif

#endif // BLE_MIDI_H
