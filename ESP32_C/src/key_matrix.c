#include "key_matrix.h"

#include <string.h>
#include "driver/gpio.h"
#include "esp_rom_sys.h"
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

// Associe chaque [ligne][colonne] à son numéro de touche (0..16), ou -1 si vide
static const int8_t KEY_MAP[KEY_MATRIX_ROWS][KEY_MATRIX_COLS] = {
    {  0,  4,  8, 11, 14 },
    {  1,  5,  9, 12, 15 },
    {  2,  6, 10, 13, 16 },
    {  3,  7, -1, -1, -1 },
};

esp_err_t key_matrix_init(key_matrix_t *matrix)
{
    if (matrix == NULL) return ESP_ERR_INVALID_ARG;
    memset(matrix, 0, sizeof(*matrix));

    // Lignes en entrée avec pull-up interne
    for (int r = 0; r < KEY_MATRIX_ROWS; r++) {
        gpio_config_t cfg = {
            .pin_bit_mask = (1ULL << ROW_PINS[r]),
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        esp_err_t err = gpio_config(&cfg);
        if (err != ESP_OK) return err;
    }

    // Colonnes en sortie drain ouvert (1 = repos haute impédance, 0 = tiré à la masse)
    for (int c = 0; c < KEY_MATRIX_COLS; c++) {
        gpio_set_level(COL_PINS[c], 1);
        gpio_config_t cfg = {
            .pin_bit_mask = (1ULL << COL_PINS[c]),
            .mode = GPIO_MODE_OUTPUT_OD,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        esp_err_t err = gpio_config(&cfg);
        if (err != ESP_OK) return err;
        gpio_set_level(COL_PINS[c], 1);
    }

    return ESP_OK;
}

void key_matrix_scan(key_matrix_t *matrix)
{
    if (matrix == NULL) return;

    // Sauvegarde l'état précédent pour détecter les appuis et relâchements
    for (int k = 0; k < KEY_MATRIX_NUM_KEYS; k++) {
        matrix->prev_pressed[k] = matrix->pressed[k];
    }

    // Active une colonne à la fois (état BAS) et lit chaque ligne
    for (int c = 0; c < KEY_MATRIX_COLS; c++) {
        gpio_set_level(COL_PINS[c], 0);
        esp_rom_delay_us(COLUMN_SETTLE_DELAY_US);

        for (int r = 0; r < KEY_MATRIX_ROWS; r++) {
            int8_t key = KEY_MAP[r][c];
            if (key < 0) continue;

            bool raw_down = (gpio_get_level(ROW_PINS[r]) == 0);

            if (raw_down != matrix->pressed[key]) {
                matrix->change_count[key]++;
                if (matrix->change_count[key] >= KEY_DEBOUNCE_SCANS) {
                    matrix->pressed[key] = raw_down;
                    matrix->change_count[key] = 0;
                }
            } else {
                matrix->change_count[key] = 0;
            }
        }

        gpio_set_level(COL_PINS[c], 1);
    }
}

bool key_matrix_just_pressed(const key_matrix_t *matrix, uint8_t key)
{
    if (matrix == NULL || key >= KEY_MATRIX_NUM_KEYS) return false;
    return matrix->pressed[key] && !matrix->prev_pressed[key];
}

bool key_matrix_just_released(const key_matrix_t *matrix, uint8_t key)
{
    if (matrix == NULL || key >= KEY_MATRIX_NUM_KEYS) return false;
    return !matrix->pressed[key] && matrix->prev_pressed[key];
}
