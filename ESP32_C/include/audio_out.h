#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AUDIO_SAMPLE_RATE_HZ    32000
#define AUDIO_BLOCK_SAMPLES     128   // 128 / 32000 = latence de bloc de 4,0 ms

// Initialise le DAC1 interne de l'ESP32 (GPIO 25) en mode DMA continu.
esp_err_t audio_out_init(uint32_t sample_rate_hz, size_t block_samples);

// Écrit un bloc d'échantillons PCM 8 bits non signés [0..255] vers le DMA du DAC.
// Bloquant jusqu'à disponibilité d'un tampon DMA (cadence la tâche audio FreeRTOS).
esp_err_t audio_out_write_u8(const uint8_t *samples, size_t count);

#ifdef __cplusplus
}
#endif

#endif // AUDIO_OUT_H
