#ifndef HARDWARE_PINS_H
#define HARDWARE_PINS_H

#include "driver/gpio.h"

// ---------------------------------------------------------
// LED D'ÉTAT ET SORTIE AUDIO
// ---------------------------------------------------------
#define PIN_LED_BUILTIN     GPIO_NUM_2
#define PIN_AUDIO_DAC       GPIO_NUM_25  // DAC1 interne (sortie audio I2S/DAC)

// ---------------------------------------------------------
// BOUTONS-POUSSOIRS (actifs à l'état BAS, pull-up interne)
// ---------------------------------------------------------
#define PIN_BUTTON_MODE     GPIO_NUM_33
#define PIN_BUTTON_OCTAVE   GPIO_NUM_15

// ---------------------------------------------------------
// BROCHES DE LA MATRICE CLAVIER (4x5, 17 touches, sans diodes)
// ---------------------------------------------------------
#define PIN_MATRIX_ROW_0    GPIO_NUM_4
#define PIN_MATRIX_ROW_1    GPIO_NUM_16
#define PIN_MATRIX_ROW_2    GPIO_NUM_17
#define PIN_MATRIX_ROW_3    GPIO_NUM_18

#define PIN_MATRIX_COL_0    GPIO_NUM_13
#define PIN_MATRIX_COL_1    GPIO_NUM_12
#define PIN_MATRIX_COL_2    GPIO_NUM_14
#define PIN_MATRIX_COL_3    GPIO_NUM_27
#define PIN_MATRIX_COL_4    GPIO_NUM_32

#endif // HARDWARE_PINS_H
