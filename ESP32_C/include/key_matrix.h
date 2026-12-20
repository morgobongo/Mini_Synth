#ifndef KEY_MATRIX_H
#define KEY_MATRIX_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define KEY_MATRIX_ROWS         4
#define KEY_MATRIX_COLS         5
#define KEY_MATRIX_NUM_KEYS     17

// Durée d'anti-rebond en microsecondes (10 ms)
#define KEY_MATRIX_DEBOUNCE_US  10000

// Masque couvrant les 17 touches valides (bits 0..16)
#define KEY_MATRIX_ALL_MASK     ((1UL << KEY_MATRIX_NUM_KEYS) - 1UL)

typedef struct {
    uint32_t stable_mask;                         // État stable des touches après anti-rebond (bit k = touche k)
    uint32_t prev_stable_mask;                    // État stable du balayage précédent (détection de fronts)
    uint32_t last_raw_mask;                       // Dernière lecture brute après anti-ghosting
    int64_t  last_change_us[KEY_MATRIX_NUM_KEYS]; // Horodatage de la dernière transition brute par touche
} key_matrix_t;

// Initialise les GPIO et remet l'état de la matrice à zéro.
// Lignes en entrée avec pull-up interne ; colonnes en drain ouvert au repos (Hi-Z).
esp_err_t key_matrix_init(key_matrix_t *matrix);

// Balaie la matrice 4x5 avec anti-ghosting et anti-rebond par touche (appeler toutes les 2 à 5 ms).
void key_matrix_scan(key_matrix_t *matrix);

// Retourne le masque de toutes les touches actuellement enfoncées (bits 0..16).
uint32_t key_matrix_get_mask(const key_matrix_t *matrix);

// Retourne le masque des touches nouvellement enfoncées lors du dernier balayage.
uint32_t key_matrix_get_just_pressed(const key_matrix_t *matrix);

// Retourne le masque des touches nouvellement relâchées lors du dernier balayage.
uint32_t key_matrix_get_just_released(const key_matrix_t *matrix);

// Retourne true si la touche spécifiée (0..16) est actuellement enfoncée.
bool key_matrix_is_pressed(const key_matrix_t *matrix, uint8_t key);

#ifdef __cplusplus
}
#endif

#endif // KEY_MATRIX_H
