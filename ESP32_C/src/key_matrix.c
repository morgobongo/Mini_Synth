#include "key_matrix.h"

#include <string.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "hardware_pins.h"

#define COLUMN_SETTLE_DELAY_US 5

static const gpio_num_t ROW_PINS[KEY_MATRIX_ROWS] = {
    PIN_MATRIX_ROW_0,
    PIN_MATRIX_ROW_1,
    PIN_MATRIX_ROW_2,
    PIN_MATRIX_ROW_3,
};

static const gpio_num_t COL_PINS[KEY_MATRIX_COLS] = {
    PIN_MATRIX_COL_0,
    PIN_MATRIX_COL_1,
    PIN_MATRIX_COL_2,
    PIN_MATRIX_COL_3,
    PIN_MATRIX_COL_4,
};

// Associe chaque intersection [ligne][colonne] à son index de touche (0 = grave, 16 = aigu).
// -1 indique une intersection non câblée.
static const int8_t KEY_MAP[KEY_MATRIX_ROWS][KEY_MATRIX_COLS] = {
    {  0,  4,  8, 11, 14 },
    {  1,  5,  9, 12, 15 },
    {  2,  6, 10, 13, 16 },
    {  3,  7, -1, -1, -1 },
};

static bool is_ghost_key(const bool raw[KEY_MATRIX_ROWS][KEY_MATRIX_COLS],
                         uint32_t stable_mask,
                         int row,
                         int col)
{
    // Sur une matrice sans diodes, 3 coins fermés d'un rectangle tirent le 4e coin à BAS.
    // Ignore une nouvelle touche si elle complète un rectangle avec >= 2 touches déjà stables.
    for (int r2 = 0; r2 < KEY_MATRIX_ROWS; r2++) {
        if (r2 == row) {
            continue;
        }
        for (int c2 = 0; c2 < KEY_MATRIX_COLS; c2++) {
            if (c2 == col) {
                continue;
            }
            if (raw[row][c2] && raw[r2][col] && raw[r2][c2]) {
                int8_t k1 = KEY_MAP[row][c2];
                int8_t k2 = KEY_MAP[r2][col];
                int8_t k3 = KEY_MAP[r2][c2];

                int confirmed = 0;
                if (k1 >= 0 && (stable_mask & (1UL << k1))) confirmed++;
                if (k2 >= 0 && (stable_mask & (1UL << k2))) confirmed++;
                if (k3 >= 0 && (stable_mask & (1UL << k3))) confirmed++;

                if (confirmed >= 2) {
                    return true;
                }
            }
        }
    }
    return false;
}

esp_err_t key_matrix_init(key_matrix_t *matrix)
{
    if (matrix == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(matrix, 0, sizeof(*matrix));

    // Configure les lignes en entrée avec pull-up interne
    uint64_t row_mask = 0;
    for (int r = 0; r < KEY_MATRIX_ROWS; r++) {
        row_mask |= (1ULL << ROW_PINS[r]);
    }

    gpio_config_t row_cfg = {
        .pin_bit_mask = row_mask,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&row_cfg);
    if (err != ESP_OK) {
        return err;
    }

    // Précharge les sorties colonnes à HAUT (Hi-Z en drain ouvert) avant d'activer la sortie
    uint64_t col_mask = 0;
    for (int c = 0; c < KEY_MATRIX_COLS; c++) {
        col_mask |= (1ULL << COL_PINS[c]);
        gpio_set_level(COL_PINS[c], 1);
    }

    // Configure les colonnes en sortie drain ouvert sans pull (1 = Hi-Z, 0 = tiré à BAS)
    gpio_config_t col_cfg = {
        .pin_bit_mask = col_mask,
        .mode = GPIO_MODE_OUTPUT_OD,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    err = gpio_config(&col_cfg);
    if (err != ESP_OK) {
        return err;
    }

    for (int c = 0; c < KEY_MATRIX_COLS; c++) {
        gpio_set_level(COL_PINS[c], 1);
    }

    return ESP_OK;
}

void key_matrix_scan(key_matrix_t *matrix)
{
    if (matrix == NULL) {
        return;
    }

    bool raw[KEY_MATRIX_ROWS][KEY_MATRIX_COLS] = { { false } };

    // Tire une colonne à BAS à la fois pendant que les autres restent en Hi-Z
    for (int c = 0; c < KEY_MATRIX_COLS; c++) {
        gpio_set_level(COL_PINS[c], 0);
        esp_rom_delay_us(COLUMN_SETTLE_DELAY_US);

        for (int r = 0; r < KEY_MATRIX_ROWS; r++) {
            raw[r][c] = (gpio_get_level(ROW_PINS[r]) == 0);
        }

        gpio_set_level(COL_PINS[c], 1);
    }

    matrix->prev_stable_mask = matrix->stable_mask;
    int64_t now_us = esp_timer_get_time();

    for (int r = 0; r < KEY_MATRIX_ROWS; r++) {
        for (int c = 0; c < KEY_MATRIX_COLS; c++) {
            int8_t key = KEY_MAP[r][c];
            if (key < 0) {
                continue;
            }

            uint32_t bit = (1UL << key);
            bool pressed = raw[r][c];

            // Applique l'anti-ghosting uniquement aux nouveaux appuis
            if (pressed && ((matrix->stable_mask & bit) == 0)) {
                if (is_ghost_key(raw, matrix->stable_mask, r, c)) {
                    pressed = false;
                }
            }

            bool last_raw = (matrix->last_raw_mask & bit) != 0;
            if (pressed != last_raw) {
                matrix->last_change_us[key] = now_us;
                if (pressed) {
                    matrix->last_raw_mask |= bit;
                } else {
                    matrix->last_raw_mask &= ~bit;
                }
            } else if ((now_us - matrix->last_change_us[key]) >= KEY_MATRIX_DEBOUNCE_US) {
                if (pressed) {
                    matrix->stable_mask |= bit;
                } else {
                    matrix->stable_mask &= ~bit;
                }
            }
        }
    }
}

uint32_t key_matrix_get_mask(const key_matrix_t *matrix)
{
    if (matrix == NULL) {
        return 0;
    }
    return matrix->stable_mask & KEY_MATRIX_ALL_MASK;
}

uint32_t key_matrix_get_just_pressed(const key_matrix_t *matrix)
{
    if (matrix == NULL) {
        return 0;
    }
    return (matrix->stable_mask & ~matrix->prev_stable_mask) & KEY_MATRIX_ALL_MASK;
}

uint32_t key_matrix_get_just_released(const key_matrix_t *matrix)
{
    if (matrix == NULL) {
        return 0;
    }
    return (~matrix->stable_mask & matrix->prev_stable_mask) & KEY_MATRIX_ALL_MASK;
}

bool key_matrix_is_pressed(const key_matrix_t *matrix, uint8_t key)
{
    if (matrix == NULL || key >= KEY_MATRIX_NUM_KEYS) {
        return false;
    }
    return (matrix->stable_mask & (1UL << key)) != 0;
}
