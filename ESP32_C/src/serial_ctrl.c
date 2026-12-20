#include "serial_ctrl.h"

#include <stdio.h>
#include <string.h>
#include "driver/uart.h"
#include "presets.h"
#include "synth_engine.h"

#define SERIAL_PORT         UART_NUM_0
#define SERIAL_RX_BUF_SIZE  1024
#define SERIAL_LINE_MAX     128

static char   s_line[SERIAL_LINE_MAX];
static size_t s_line_len = 0;
static bool   s_ready = false;

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static bool apply_param(int idx, const char *key, float val)
{
    if (idx < 0 || idx >= (int)presets_count()) return false;

    preset_t *p = presets_get_mutable((uint8_t)idx);

    if (strcmp(key, "num_voices") == 0) {
        p->num_voices = (val > 1.5f) ? 4 : 1;
    } else if (strcmp(key, "osc1_wave") == 0) {
        p->osc1_wave = (waveform_t)((int)clampf(val, 0.0f, 3.0f));
    } else if (strcmp(key, "osc1_octave") == 0) {
        p->osc1_octave = (int8_t)clampf(val, -2.0f, 2.0f);
    } else if (strcmp(key, "osc1_level") == 0) {
        p->osc1_level = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "osc2_wave") == 0) {
        p->osc2_wave = (waveform_t)((int)clampf(val, 0.0f, 3.0f));
    } else if (strcmp(key, "osc2_octave") == 0) {
        p->osc2_octave = (int8_t)clampf(val, -2.0f, 2.0f);
    } else if (strcmp(key, "osc2_detune_cents") == 0) {
        p->osc2_detune_cents = clampf(val, -50.0f, 50.0f);
    } else if (strcmp(key, "osc2_level") == 0) {
        p->osc2_level = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "noise_level") == 0) {
        p->noise_level = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "ring_mod_level") == 0) {
        p->ring_mod_level = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "glide_ms") == 0) {
        p->glide_ms = clampf(val, 0.0f, 500.0f);
    } else if (strcmp(key, "attack_ms") == 0) {
        p->attack_ms = clampf(val, 1.0f, 2000.0f);
    } else if (strcmp(key, "decay_ms") == 0) {
        p->decay_ms = clampf(val, 1.0f, 2000.0f);
    } else if (strcmp(key, "sustain_level") == 0) {
        p->sustain_level = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "release_ms") == 0) {
        p->release_ms = clampf(val, 1.0f, 3000.0f);
    } else if (strcmp(key, "filter_enabled") == 0) {
        p->filter_enabled = (val > 0.5f);
    } else if (strcmp(key, "filter_type") == 0) {
        p->filter_type = (filter_type_t)((int)clampf(val, 0.0f, 3.0f));
    } else if (strcmp(key, "filter_cutoff_hz") == 0) {
        p->filter_cutoff_hz = clampf(val, 20.0f, 12000.0f);
    } else if (strcmp(key, "filter_contour") == 0) {
        p->filter_contour = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "mod_type") == 0) {
        p->mod_type = (mod_type_t)((int)clampf(val, 0.0f, 3.0f));
    } else if (strcmp(key, "vib_rate_hz") == 0) {
        p->vib_rate_hz = clampf(val, 0.0f, 20.0f);
    } else if (strcmp(key, "vib_depth_semitones") == 0) {
        p->vib_depth_semitones = clampf(val, 0.0f, 2.0f);
    } else if (strcmp(key, "trem_rate_hz") == 0) {
        p->trem_rate_hz = clampf(val, 0.0f, 20.0f);
    } else if (strcmp(key, "trem_depth") == 0) {
        p->trem_depth = clampf(val, 0.0f, 1.0f);
    } else if (strcmp(key, "master_volume") == 0) {
        p->master_volume = clampf(val, 0.0f, 1.0f);
    } else {
        return false;
    }

    return true;
}

static bool parse_line(const char *line, serial_cmd_t *out)
{
    int arg = 0;
    char key[32];
    float val = 0.0f;

    if (sscanf(line, "PARAM %d %31s %f", &arg, key, &val) == 3) {
        if (apply_param(arg, key, val)) {
            out->type = SER_CMD_PARAM_UPDATED;
            out->value = (int8_t)arg;
            return true;
        }
        return false;
    }

    if (sscanf(line, "SELECT %d", &arg) == 1) {
        if (arg >= 0 && arg < (int)presets_count()) {
            out->type = SER_CMD_SELECT;
            out->value = (int8_t)arg;
            return true;
        }
        return false;
    }

    if (sscanf(line, "OCTAVE %d", &arg) == 1) {
        if (arg >= 1 && arg <= 6) {
            out->type = SER_CMD_OCTAVE;
            out->value = (int8_t)arg;
            return true;
        }
        return false;
    }

    if (sscanf(line, "NOTE_ON %d", &arg) == 1) {
        if (arg >= 0 && arg < SYNTH_NUM_KEYS) {
            out->type = SER_CMD_NOTE_ON;
            out->value = (int8_t)arg;
            return true;
        }
        return false;
    }

    if (sscanf(line, "NOTE_OFF %d", &arg) == 1) {
        if (arg >= 0 && arg < SYNTH_NUM_KEYS) {
            out->type = SER_CMD_NOTE_OFF;
            out->value = (int8_t)arg;
            return true;
        }
        return false;
    }

    if (strcmp(line, "PANIC") == 0) {
        out->type = SER_CMD_PANIC;
        out->value = 0;
        return true;
    }

    return false;
}

esp_err_t serial_ctrl_init(void)
{
    s_line_len = 0;

    if (!uart_is_driver_installed(SERIAL_PORT)) {
        esp_err_t err = uart_driver_install(SERIAL_PORT, SERIAL_RX_BUF_SIZE, 0, 0, NULL, 0);
        if (err != ESP_OK) return err;
    }

    s_ready = true;
    return ESP_OK;
}

bool serial_ctrl_read_cmd(serial_cmd_t *out)
{
    if (!s_ready || out == NULL) return false;

    uint8_t byte = 0;
    while (uart_read_bytes(SERIAL_PORT, &byte, 1, 0) == 1) {
        char c = (char)byte;
        if (c == '\r') continue;

        if (c == '\n') {
            s_line[s_line_len] = '\0';
            s_line_len = 0;
            if (s_line[0] != '\0' && parse_line(s_line, out)) {
                return true;
            }
        } else if (s_line_len < (SERIAL_LINE_MAX - 1)) {
            s_line[s_line_len++] = c;
        } else {
            // Ligne trop longue : repart à zéro
            s_line_len = 0;
        }
    }

    return false;
}
