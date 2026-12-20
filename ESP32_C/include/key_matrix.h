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

// Nombre de lectures identiques consécutives pour valider une touche (2 x 5 ms = 10 ms)
#define KEY_DEBOUNCE_SCANS      2

typedef struct {
    bool    pressed[KEY_MATRIX_NUM_KEYS];      // État stable actuel de chaque touche
    bool    prev_pressed[KEY_MATRIX_NUM_KEYS]; // État au balayage précédent
    uint8_t change_count[KEY_MATRIX_NUM_KEYS]; // Compteur simple d'anti-rebond
} key_matrix_t;

// Initialise les GPIO de la matrice clavier (lignes en entrée pull-up, colonnes en drain ouvert).
esp_err_t key_matrix_init(key_matrix_t *matrix);

// Balaie la matrice 4x5 et met à jour l'état des 17 touches.
void key_matrix_scan(key_matrix_t *matrix);

// Retourne true si la touche vient d'être enfoncée.
bool key_matrix_just_pressed(const key_matrix_t *matrix, uint8_t key);

// Retourne true si la touche vient d'être relâchée.
bool key_matrix_just_released(const key_matrix_t *matrix, uint8_t key);

#ifdef __cplusplus
}
#endif

#endif // KEY_MATRIX_H
