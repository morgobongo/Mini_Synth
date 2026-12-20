#include "serial_ctrl.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "driver/uart.h"
#include "presets.h"
#include "synth_engine.h"

#define SERIAL_UART_PORT        UART_NUM_0
#define SERIAL_RX_BUF_SIZE      2048
#define SERIAL_LINE_MAX_LEN     768
#define SERIAL_PROTO_VERSION    1
#define SERIAL_PROTO_PREFIX     "@SYNTH:"

static serial_ctrl_callbacks_t s_cb;
static bool   s_ready = false;
static char   s_line_buf[SERIAL_LINE_MAX_LEN];
static size_t s_line_len = 0;
static bool   s_line_overflow = false;

static double round_json_num(float value)
{
    return (double)roundf(value * 1000.0f) / 1000.0;
}

static void send_json(cJSON *root)
{
    if (root == NULL) return;

    char *json_str = cJSON_PrintUnformatted(root);
    if (json_str != NULL) {
        uart_write_bytes(SERIAL_UART_PORT, SERIAL_PROTO_PREFIX, strlen(SERIAL_PROTO_PREFIX));
        uart_write_bytes(SERIAL_UART_PORT, json_str, strlen(json_str));
        uart_write_bytes(SERIAL_UART_PORT, "\n", 1);
        cJSON_free(json_str);
    }
}

static void send_ack(const char *cmd, int index, bool ok)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return;

    cJSON_AddStringToObject(root, "type", "ack");
    cJSON_AddStringToObject(root, "cmd", cmd);
    if (index >= 0) {
        cJSON_AddNumberToObject(root, "index", index);
    }
    cJSON_AddBoolToObject(root, "ok", ok);
    send_json(root);
    cJSON_Delete(root);
}

static void send_error(const char *msg)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return;

    cJSON_AddStringToObject(root, "type", "err");
    cJSON_AddStringToObject(root, "msg", msg);
    send_json(root);
    cJSON_Delete(root);
}

static void send_hello(void)
{
    uint8_t active = 0;
    int8_t octave = SYNTH_DEFAULT_OCTAVE;
    bool alt = false;
    if (s_cb.get_state != NULL) {
        s_cb.get_state(&active, &octave, &alt);
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return;

    cJSON_AddStringToObject(root, "type", "hello");
    cJSON_AddNumberToObject(root, "version", SERIAL_PROTO_VERSION);
    cJSON_AddNumberToObject(root, "count", presets_count());
    cJSON_AddNumberToObject(root, "active", active);
    cJSON_AddNumberToObject(root, "octave", octave);
    cJSON_AddBoolToObject(root, "alt", alt);
    send_json(root);
    cJSON_Delete(root);
}

static void send_preset(uint8_t index)
{
    if (index >= presets_count()) {
        send_error("invalid_index");
        return;
    }

    preset_t p;
    presets_get_copy(index, &p);

    cJSON *root = cJSON_CreateObject();
    cJSON *data = cJSON_CreateObject();
    if (root == NULL || data == NULL) {
        cJSON_Delete(root);
        cJSON_Delete(data);
        return;
    }

    cJSON_AddStringToObject(data, "name", p.name);
    cJSON_AddNumberToObject(data, "num_voices", p.num_voices);

    cJSON_AddNumberToObject(data, "osc1_wave", (int)p.osc1_wave);
    cJSON_AddNumberToObject(data, "osc1_octave", p.osc1_octave);
    cJSON_AddNumberToObject(data, "osc1_level", round_json_num(p.osc1_level));

    cJSON_AddNumberToObject(data, "osc2_wave", (int)p.osc2_wave);
    cJSON_AddNumberToObject(data, "osc2_octave", p.osc2_octave);
    cJSON_AddNumberToObject(data, "osc2_detune_cents", round_json_num(p.osc2_detune_cents));
    cJSON_AddNumberToObject(data, "osc2_level", round_json_num(p.osc2_level));

    cJSON_AddNumberToObject(data, "noise_level", round_json_num(p.noise_level));
    cJSON_AddNumberToObject(data, "ring_mod_level", round_json_num(p.ring_mod_level));

    cJSON_AddNumberToObject(data, "glide_ms", round_json_num(p.glide_ms));
    cJSON_AddNumberToObject(data, "attack_ms", round_json_num(p.attack_ms));
    cJSON_AddNumberToObject(data, "decay_ms", round_json_num(p.decay_ms));
    cJSON_AddNumberToObject(data, "sustain_level", round_json_num(p.sustain_level));
    cJSON_AddNumberToObject(data, "release_ms", round_json_num(p.release_ms));

    cJSON_AddBoolToObject(data, "filter_enabled", p.filter_enabled);
    cJSON_AddNumberToObject(data, "filter_type", (int)p.filter_type);
    cJSON_AddNumberToObject(data, "filter_cutoff_hz", round_json_num(p.filter_cutoff_hz));
    cJSON_AddNumberToObject(data, "filter_resonance", round_json_num(p.filter_resonance));
    cJSON_AddNumberToObject(data, "filter_contour", round_json_num(p.filter_contour));

    cJSON_AddNumberToObject(data, "mod_type", (int)p.mod_type);
    cJSON_AddNumberToObject(data, "vib_rate_hz", round_json_num(p.vib_rate_hz));
    cJSON_AddNumberToObject(data, "vib_depth_semitones", round_json_num(p.vib_depth_semitones));
    cJSON_AddNumberToObject(data, "trem_rate_hz", round_json_num(p.trem_rate_hz));
    cJSON_AddNumberToObject(data, "trem_depth", round_json_num(p.trem_depth));

    cJSON_AddNumberToObject(data, "master_volume", round_json_num(p.master_volume));

    cJSON_AddStringToObject(root, "type", "preset");
    cJSON_AddNumberToObject(root, "index", index);
    cJSON_AddItemToObject(root, "data", data);

    send_json(root);
    cJSON_Delete(root);
}

static void read_json_float(const cJSON *obj, const char *key, float *dst)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsNumber(item)) {
        *dst = (float)item->valuedouble;
    }
}

static void read_json_int(const cJSON *obj, const char *key, int *dst)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsNumber(item)) {
        *dst = item->valueint;
    }
}

static void read_json_bool(const cJSON *obj, const char *key, bool *dst)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsBool(item)) {
        *dst = cJSON_IsTrue(item);
    } else if (cJSON_IsNumber(item)) {
        *dst = (item->valueint != 0);
    }
}

static bool apply_json_to_preset(uint8_t index, const char *json_str)
{
    cJSON *obj = cJSON_Parse(json_str);
    if (obj == NULL || !cJSON_IsObject(obj)) {
        cJSON_Delete(obj);
        return false;
    }

    preset_t p;
    presets_get_copy(index, &p);

    const cJSON *name_item = cJSON_GetObjectItemCaseSensitive(obj, "name");
    if (cJSON_IsString(name_item) && name_item->valuestring != NULL) {
        size_t len = strnlen(name_item->valuestring, PRESET_NAME_MAX_LEN - 1);
        memcpy(p.name, name_item->valuestring, len);
        p.name[len] = '\0';
    }

    int tmp_int = 0;

    tmp_int = (int)p.num_voices;
    read_json_int(obj, "num_voices", &tmp_int);
    p.num_voices = (tmp_int > 1) ? 4U : 1U;

    tmp_int = (int)p.osc1_wave;
    read_json_int(obj, "osc1_wave", &tmp_int);
    p.osc1_wave = (waveform_t)tmp_int;

    tmp_int = (int)p.osc1_octave;
    read_json_int(obj, "osc1_octave", &tmp_int);
    p.osc1_octave = (int8_t)tmp_int;

    read_json_float(obj, "osc1_level", &p.osc1_level);

    tmp_int = (int)p.osc2_wave;
    read_json_int(obj, "osc2_wave", &tmp_int);
    p.osc2_wave = (waveform_t)tmp_int;

    tmp_int = (int)p.osc2_octave;
    read_json_int(obj, "osc2_octave", &tmp_int);
    p.osc2_octave = (int8_t)tmp_int;

    read_json_float(obj, "osc2_detune_cents", &p.osc2_detune_cents);
    read_json_float(obj, "osc2_level", &p.osc2_level);

    read_json_float(obj, "noise_level", &p.noise_level);
    read_json_float(obj, "ring_mod_level", &p.ring_mod_level);

    read_json_float(obj, "glide_ms", &p.glide_ms);
    read_json_float(obj, "attack_ms", &p.attack_ms);
    read_json_float(obj, "decay_ms", &p.decay_ms);
    read_json_float(obj, "sustain_level", &p.sustain_level);
    read_json_float(obj, "release_ms", &p.release_ms);

    read_json_bool(obj, "filter_enabled", &p.filter_enabled);

    tmp_int = (int)p.filter_type;
    read_json_int(obj, "filter_type", &tmp_int);
    p.filter_type = (filter_type_t)tmp_int;

    read_json_float(obj, "filter_cutoff_hz", &p.filter_cutoff_hz);
    read_json_float(obj, "filter_resonance", &p.filter_resonance);
    read_json_float(obj, "filter_contour", &p.filter_contour);

    tmp_int = (int)p.mod_type;
    read_json_int(obj, "mod_type", &tmp_int);
    p.mod_type = (mod_type_t)tmp_int;

    read_json_float(obj, "vib_rate_hz", &p.vib_rate_hz);
    read_json_float(obj, "vib_depth_semitones", &p.vib_depth_semitones);
    read_json_float(obj, "trem_rate_hz", &p.trem_rate_hz);
    read_json_float(obj, "trem_depth", &p.trem_depth);

    read_json_float(obj, "master_volume", &p.master_volume);

    cJSON_Delete(obj);

    // Enregistre en RAM (borné) et applique immédiatement si actif
    presets_set(index, &p);
    if (s_cb.on_update_preset != NULL) {
        s_cb.on_update_preset(index);
    }
    return true;
}

static bool parse_index_arg(const char *arg, uint8_t *out_idx)
{
    if (arg == NULL || *arg == '\0') return false;
    char *end = NULL;
    long val = strtol(arg, &end, 10);
    if (end == arg || val < 0 || val >= (long)presets_count()) {
        return false;
    }
    *out_idx = (uint8_t)val;
    return true;
}

static void handle_command(char *line)
{
    // Supprime les espaces en début de ligne
    while (*line != '\0' && isspace((unsigned char)*line)) {
        line++;
    }
    if (*line == '\0') return;

    if (strcmp(line, "PING") == 0) {
        send_hello();
        return;
    }

    if (strcmp(line, "GET_ALL") == 0) {
        send_hello();
        for (uint8_t i = 0; i < presets_count(); i++) {
            send_preset(i);
        }
        return;
    }

    if (strncmp(line, "GET ", 4) == 0) {
        uint8_t idx = 0;
        if (!parse_index_arg(line + 4, &idx)) {
            send_error("invalid_index");
            return;
        }
        send_preset(idx);
        return;
    }

    if (strncmp(line, "SELECT ", 7) == 0) {
        uint8_t idx = 0;
        if (!parse_index_arg(line + 7, &idx)) {
            send_error("invalid_index");
            return;
        }
        if (s_cb.on_select_preset != NULL) {
            s_cb.on_select_preset(idx);
        }
        send_ack("select", (int)idx, true);
        return;
    }

    if (strncmp(line, "OCTAVE ", 7) == 0) {
        int oct = atoi(line + 7);
        if (oct < 1 || oct > 6) {
            send_error("invalid_octave");
            return;
        }
        if (s_cb.on_set_octave != NULL) {
            s_cb.on_set_octave((int8_t)oct);
        }
        send_ack("octave", oct, true);
        return;
    }

    if (strncmp(line, "SET ", 4) == 0) {
        char *p = line + 4;
        char *end = NULL;
        long idx = strtol(p, &end, 10);
        if (end == p || idx < 0 || idx >= (long)presets_count()) {
            send_error("invalid_index");
            return;
        }
        while (*end != '\0' && isspace((unsigned char)*end)) {
            end++;
        }
        if (*end != '{') {
            send_error("invalid_json");
            return;
        }
        if (!apply_json_to_preset((uint8_t)idx, end)) {
            send_error("parse_failed");
            return;
        }
        send_ack("set", (int)idx, true);
        return;
    }

    if (strcmp(line, "SAVE_ALL") == 0) {
        esp_err_t err = presets_save_all();
        send_ack("save_all", -1, err == ESP_OK);
        return;
    }

    if (strncmp(line, "SAVE ", 5) == 0) {
        uint8_t idx = 0;
        if (!parse_index_arg(line + 5, &idx)) {
            send_error("invalid_index");
            return;
        }
        esp_err_t err = presets_save(idx);
        send_ack("save", (int)idx, err == ESP_OK);
        return;
    }

    if (strcmp(line, "RESET_ALL") == 0) {
        esp_err_t err = presets_reset_all();
        uint8_t active = 0;
        int8_t oct = SYNTH_DEFAULT_OCTAVE;
        bool alt = false;
        if (s_cb.get_state != NULL) {
            s_cb.get_state(&active, &oct, &alt);
        }
        if (s_cb.on_update_preset != NULL) {
            s_cb.on_update_preset(active);
        }
        for (uint8_t i = 0; i < presets_count(); i++) {
            send_preset(i);
        }
        send_ack("reset_all", -1, err == ESP_OK);
        return;
    }

    if (strncmp(line, "RESET ", 6) == 0) {
        uint8_t idx = 0;
        if (!parse_index_arg(line + 6, &idx)) {
            send_error("invalid_index");
            return;
        }
        esp_err_t err = presets_reset(idx);
        if (s_cb.on_update_preset != NULL) {
            s_cb.on_update_preset(idx);
        }
        send_preset(idx);
        send_ack("reset", (int)idx, err == ESP_OK);
        return;
    }

    if (strncmp(line, "NOTE_ON ", 8) == 0) {
        int key = atoi(line + 8);
        if (key >= 0 && key < SYNTH_NUM_KEYS && s_cb.on_note_on != NULL) {
            s_cb.on_note_on((uint8_t)key);
        }
        return;
    }

    if (strncmp(line, "NOTE_OFF ", 9) == 0) {
        int key = atoi(line + 9);
        if (key >= 0 && key < SYNTH_NUM_KEYS && s_cb.on_note_off != NULL) {
            s_cb.on_note_off((uint8_t)key);
        }
        return;
    }

    if (strcmp(line, "PANIC") == 0) {
        if (s_cb.on_all_notes_off != NULL) {
            s_cb.on_all_notes_off();
        }
        send_ack("panic", -1, true);
        return;
    }

    send_error("unknown_cmd");
}

esp_err_t serial_ctrl_init(const serial_ctrl_callbacks_t *callbacks)
{
    if (callbacks != NULL) {
        s_cb = *callbacks;
    } else {
        memset(&s_cb, 0, sizeof(s_cb));
    }

    s_line_len = 0;
    s_line_overflow = false;

    // Installe le tampon RX sur UART0 sans perturber la sortie console TX existante
    if (!uart_is_driver_installed(SERIAL_UART_PORT)) {
        esp_err_t err = uart_driver_install(SERIAL_UART_PORT, SERIAL_RX_BUF_SIZE, 0, 0, NULL, 0);
        if (err != ESP_OK) {
            return err;
        }
    }

    s_ready = true;
    return ESP_OK;
}

void serial_ctrl_poll(void)
{
    if (!s_ready) return;

    uint8_t chunk[64];
    int n = 0;

    // Vide tout le tampon RX disponible sans bloquer la boucle de contrôle
    while ((n = uart_read_bytes(SERIAL_UART_PORT, chunk, sizeof(chunk), 0)) > 0) {
        for (int i = 0; i < n; i++) {
            char c = (char)chunk[i];
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                if (!s_line_overflow && s_line_len > 0) {
                    s_line_buf[s_line_len] = '\0';
                    handle_command(s_line_buf);
                }
                s_line_len = 0;
                s_line_overflow = false;
            } else if (!s_line_overflow) {
                if (s_line_len < (sizeof(s_line_buf) - 1)) {
                    s_line_buf[s_line_len++] = c;
                } else {
                    s_line_overflow = true;
                }
            }
        }
    }
}

void serial_ctrl_notify_state(uint8_t active_preset, int8_t octave, bool alt_mode)
{
    if (!s_ready) return;

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) return;

    cJSON_AddStringToObject(root, "type", "state");
    cJSON_AddNumberToObject(root, "active", active_preset);
    cJSON_AddNumberToObject(root, "octave", octave);
    cJSON_AddBoolToObject(root, "alt", alt_mode);
    send_json(root);
    cJSON_Delete(root);
}
