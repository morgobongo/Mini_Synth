#ifndef SERIAL_CTRL_H
#define SERIAL_CTRL_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SER_CMD_NONE = 0,
    SER_CMD_SELECT,
    SER_CMD_OCTAVE,
    SER_CMD_PARAM_UPDATED,
    SER_CMD_NOTE_ON,
    SER_CMD_NOTE_OFF,
    SER_CMD_PANIC,
} serial_cmd_type_t;

typedef struct {
    serial_cmd_type_t type;
    int8_t            value; // Index de preset, octave ou numéro de touche
} serial_cmd_t;

// Initialise le tampon de réception sur UART0 (115200 bauds).
esp_err_t serial_ctrl_init(void);

// Lit la prochaine commande reçue sur UART0 sans bloquer.
// Retourne true si une commande complète a été décodée dans *out.
bool serial_ctrl_read_cmd(serial_cmd_t *out);

#ifdef __cplusplus
}
#endif

#endif // SERIAL_CTRL_H
