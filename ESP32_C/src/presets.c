#include "presets.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PRESETS_NVS_NAMESPACE "synth_cfg"
#define PRESETS_NVS_KEY_HASH "bank_hash"
#define PRESETS_NVS_MAGIC 0x53594E54UL // 'SYNT'
#define PRESETS_NVS_VERSION 1U

typedef struct {
  uint32_t magic;
  uint32_t version;
  preset_t data;
} preset_nvs_blob_t;

static const char *TAG = "presets";

// BEGIN_FACTORY_PRESETS
#define PRESETS_BANK_ID "bank_2"
#define PRESETS_BANK_NAME "Bank 2"
#define PRESETS_BANK_HASH 0x0348941EUL

static const preset_t FACTORY_PRESETS[PRESETS_COUNT] = {
    // 0 : Lead #1 (mono)
    {
        .name = "Lead #1",
        .num_voices = 1,
        .osc1_wave = WAVE_SQUARE,
        .osc1_octave = 0,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_SQUARE,
        .osc2_octave = 0,
        .osc2_detune_cents = 0.0f,
        .osc2_level = 0.0f,
        .noise_level = 0.0f,
        .ring_mod_level = 0.0f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 5.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f,
        .trem_depth = 0.0f,
        .master_volume = 0.55f,
    },
    // 1 : Lead vibe (mono)
    {
        .name = "Lead vibe",
        .num_voices = 1,
        .osc1_wave = WAVE_SQUARE,
        .osc1_octave = 0,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_SAW,
        .osc2_octave = 1,
        .osc2_detune_cents = 0.0f,
        .osc2_level = 0.44f,
        .noise_level = 0.03f,
        .ring_mod_level = 0.65f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 5.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_VIBRATO,
        .vib_rate_hz = 4.4f,
        .vib_depth_semitones = 0.12f,
        .trem_rate_hz = 6.9f,
        .trem_depth = 0.49f,
        .master_volume = 0.55f,
    },
    // 2 : Sawtooth Lead (mono)
    {
        .name = "Sawtooth Lead",
        .num_voices = 1,
        .osc1_wave = WAVE_SAW,
        .osc1_octave = 0,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_TRIANGLE,
        .osc2_octave = 1,
        .osc2_detune_cents = 0.0f,
        .osc2_level = 0.24f,
        .noise_level = 0.0f,
        .ring_mod_level = 0.45f,
        .glide_ms = 124.0f,
        .attack_ms = 2.0f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 5.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_BANDPASS,
        .filter_cutoff_hz = 8827.3f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f,
        .trem_depth = 0.0f,
        .master_volume = 0.55f,
    },
    // 3 : Bass #1 (mono)
    {
        .name = "Bass #1",
        .num_voices = 1,
        .osc1_wave = WAVE_SQUARE,
        .osc1_octave = -2,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_SAW,
        .osc2_octave = -1,
        .osc2_detune_cents = -0.5f,
        .osc2_level = 0.68f,
        .noise_level = 0.02f,
        .ring_mod_level = 0.0f,
        .glide_ms = 51.0f,
        .attack_ms = 41.1f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 224.1f,
        .filter_enabled = true,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 3651.3f,
        .filter_resonance = 0.57f,
        .filter_contour = 0.35f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 9.4f,
        .trem_depth = 0.0f,
        .master_volume = 0.55f,
    },
    // 4 : Organ (poly 4 voix)
    {
        .name = "Organ",
        .num_voices = 4,
        .osc1_wave = WAVE_SQUARE,
        .osc1_octave = 0,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_TRIANGLE,
        .osc2_octave = 0,
        .osc2_detune_cents = 0.0f,
        .osc2_level = 0.76f,
        .noise_level = 0.02f,
        .ring_mod_level = 0.43f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 5.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f,
        .trem_depth = 0.0f,
        .master_volume = 0.64f,
    },
    // 5 : Sine pad (poly 4 voix)
    {
        .name = "Sine pad",
        .num_voices = 4,
        .osc1_wave = WAVE_SINE,
        .osc1_octave = 0,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_SINE,
        .osc2_octave = 1,
        .osc2_detune_cents = 0.0f,
        .osc2_level = 0.5f,
        .noise_level = 0.0f,
        .ring_mod_level = 0.08f,
        .glide_ms = 15.0f,
        .attack_ms = 2.0f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 5.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_CHORUS,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.17f,
        .trem_rate_hz = 2.0f,
        .trem_depth = 0.0f,
        .master_volume = 0.8f,
    },
    // 6 : Triangle pad (poly 4 voix)
    {
        .name = "Triangle pad",
        .num_voices = 4,
        .osc1_wave = WAVE_TRIANGLE,
        .osc1_octave = 0,
        .osc1_level = 1.0f,
        .osc2_wave = WAVE_SINE,
        .osc2_octave = -2,
        .osc2_detune_cents = 24.5f,
        .osc2_level = 0.34f,
        .noise_level = 0.0f,
        .ring_mod_level = 0.0f,
        .glide_ms = 0.0f,
        .attack_ms = 2.0f,
        .decay_ms = 2.0f,
        .sustain_level = 1.0f,
        .release_ms = 5.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 10000.0f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f,
        .trem_depth = 0.0f,
        .master_volume = 0.93f,
    },
    // 7 : Pad #1 (poly 4 voix)
    {
        .name = "Pad #1",
        .num_voices = 4,
        .osc1_wave = WAVE_SINE,
        .osc1_octave = 0,
        .osc1_level = 0.76f,
        .osc2_wave = WAVE_TRIANGLE,
        .osc2_octave = -1,
        .osc2_detune_cents = 0.0f,
        .osc2_level = 0.5f,
        .noise_level = 0.02f,
        .ring_mod_level = 0.46f,
        .glide_ms = 15.0f,
        .attack_ms = 22.7f,
        .decay_ms = 6.4f,
        .sustain_level = 1.0f,
        .release_ms = 130.0f,
        .filter_enabled = false,
        .filter_type = FILTER_TYPE_LOWPASS,
        .filter_cutoff_hz = 12000.0f,
        .filter_resonance = 0.0f,
        .filter_contour = 0.0f,
        .mod_type = MOD_TYPE_NONE,
        .vib_rate_hz = 3.0f,
        .vib_depth_semitones = 0.0f,
        .trem_rate_hz = 2.0f,
        .trem_depth = 0.0f,
        .master_volume = 0.72f,
    },
};
// END_FACTORY_PRESETS

static preset_t s_presets[PRESETS_COUNT];
static bool s_initialized = false;
static bool s_nvs_ready = false;
static portMUX_TYPE s_presets_mux = portMUX_INITIALIZER_UNLOCKED;

static inline float clampf(float v, float lo, float hi) {
  if (v < lo)
    return lo;
  if (v > hi)
    return hi;
  return v;
}

static inline int8_t clamp_i8(int8_t v, int8_t lo, int8_t hi) {
  if (v < lo)
    return lo;
  if (v > hi)
    return hi;
  return v;
}

static void make_nvs_key(uint8_t index, char *buf, size_t len) {
  snprintf(buf, len, "p%u", (unsigned)(index % PRESETS_COUNT));
}

void presets_clamp(preset_t *p) {
  if (p == NULL)
    return;

  p->name[PRESET_NAME_MAX_LEN - 1] = '\0';
  if (p->name[0] == '\0') {
    static const char fallback[] = "Preset";
    memcpy(p->name, fallback, sizeof(fallback));
  }

  p->num_voices = (p->num_voices > 1U) ? 4U : 1U;

  if ((unsigned)p->osc1_wave > (unsigned)WAVE_TRIANGLE)
    p->osc1_wave = WAVE_SQUARE;
  p->osc1_octave = clamp_i8(p->osc1_octave, -2, 2);
  p->osc1_level = clampf(p->osc1_level, 0.0f, 1.0f);

  if ((unsigned)p->osc2_wave > (unsigned)WAVE_TRIANGLE)
    p->osc2_wave = WAVE_SQUARE;
  p->osc2_octave = clamp_i8(p->osc2_octave, -2, 2);
  p->osc2_detune_cents = clampf(p->osc2_detune_cents, -50.0f, 50.0f);
  p->osc2_level = clampf(p->osc2_level, 0.0f, 1.0f);

  p->noise_level = clampf(p->noise_level, 0.0f, 1.0f);
  p->ring_mod_level = clampf(p->ring_mod_level, 0.0f, 1.0f);

  p->glide_ms = clampf(p->glide_ms, 0.0f, 500.0f);
  p->attack_ms = clampf(p->attack_ms, 1.0f, 2000.0f);
  p->decay_ms = clampf(p->decay_ms, 1.0f, 2000.0f);
  p->sustain_level = clampf(p->sustain_level, 0.0f, 1.0f);
  p->release_ms = clampf(p->release_ms, 1.0f, 3000.0f);

  if ((unsigned)p->filter_type > (unsigned)FILTER_TYPE_ACID)
    p->filter_type = FILTER_TYPE_LOWPASS;
  p->filter_cutoff_hz = clampf(p->filter_cutoff_hz, 20.0f, 12000.0f);
  p->filter_resonance = clampf(p->filter_resonance, 0.0f, 1.0f);
  p->filter_contour = clampf(p->filter_contour, 0.0f, 1.0f);

  if ((unsigned)p->mod_type > (unsigned)MOD_TYPE_TREMOLO)
    p->mod_type = MOD_TYPE_NONE;
  p->vib_rate_hz = clampf(p->vib_rate_hz, 0.0f, 20.0f);
  p->vib_depth_semitones = clampf(p->vib_depth_semitones, 0.0f, 2.0f);
  p->trem_rate_hz = clampf(p->trem_rate_hz, 0.0f, 20.0f);
  p->trem_depth = clampf(p->trem_depth, 0.0f, 1.0f);

  p->master_volume = clampf(p->master_volume, 0.0f, 1.0f);
}

static void ensure_initialized(void) {
  if (!s_initialized) {
    memcpy(s_presets, FACTORY_PRESETS, sizeof(s_presets));
    s_initialized = true;
  }
}

esp_err_t presets_init(void) {
  ensure_initialized();

  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
      err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_LOGW(TAG, "NVS partition reset required, erasing...");
    err = nvs_flash_erase();
    if (err == ESP_OK) {
      err = nvs_flash_init();
    }
  }

  if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS init failed (%s), using factory presets",
             esp_err_to_name(err));
    s_nvs_ready = false;
    return err;
  }

  s_nvs_ready = true;

  nvs_handle_t handle;
  err = nvs_open(PRESETS_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    ESP_LOGW(TAG, "NVS open failed (%s)", esp_err_to_name(err));
    return err;
  }

  // Si une nouvelle banque a été compilée, efface les anciens overrides NVS
  uint32_t saved_hash = 0;
  esp_err_t hash_err = nvs_get_u32(handle, PRESETS_NVS_KEY_HASH, &saved_hash);
  if (hash_err != ESP_OK || saved_hash != PRESETS_BANK_HASH) {
    if (hash_err == ESP_OK) {
      ESP_LOGI(TAG, "Compiled bank changed (%s), clearing previous NVS presets",
               PRESETS_BANK_NAME);
    } else {
      ESP_LOGI(TAG, "Initializing NVS for bank: %s", PRESETS_BANK_NAME);
    }
    nvs_erase_all(handle);
    nvs_set_u32(handle, PRESETS_NVS_KEY_HASH, PRESETS_BANK_HASH);
    nvs_commit(handle);
    nvs_close(handle);
    return ESP_OK;
  }

  int loaded = 0;
  for (uint8_t i = 0; i < PRESETS_COUNT; i++) {
    char key[8];
    make_nvs_key(i, key, sizeof(key));

    preset_nvs_blob_t blob;
    size_t blob_size = sizeof(blob);
    if (nvs_get_blob(handle, key, &blob, &blob_size) == ESP_OK &&
        blob_size == sizeof(blob) && blob.magic == PRESETS_NVS_MAGIC &&
        blob.version == PRESETS_NVS_VERSION) {
      presets_clamp(&blob.data);
      taskENTER_CRITICAL(&s_presets_mux);
      s_presets[i] = blob.data;
      taskEXIT_CRITICAL(&s_presets_mux);
      loaded++;
    }
  }

  nvs_close(handle);
  ESP_LOGI(TAG, "Bank '%s' ready (%d/%u overrides loaded from NVS)",
           PRESETS_BANK_NAME, loaded, (unsigned)PRESETS_COUNT);
  return ESP_OK;
}

const preset_t *presets_get(uint8_t index) {
  ensure_initialized();
  return &s_presets[index % PRESETS_COUNT];
}

void presets_get_copy(uint8_t index, preset_t *out) {
  if (out == NULL)
    return;
  ensure_initialized();

  uint8_t slot = index % PRESETS_COUNT;
  taskENTER_CRITICAL(&s_presets_mux);
  *out = s_presets[slot];
  taskEXIT_CRITICAL(&s_presets_mux);
}

uint8_t presets_count(void) { return PRESETS_COUNT; }

void presets_set(uint8_t index, const preset_t *preset) {
  if (preset == NULL)
    return;
  ensure_initialized();

  preset_t clean = *preset;
  presets_clamp(&clean);

  uint8_t slot = index % PRESETS_COUNT;
  taskENTER_CRITICAL(&s_presets_mux);
  s_presets[slot] = clean;
  taskEXIT_CRITICAL(&s_presets_mux);
}

esp_err_t presets_save(uint8_t index) {
  ensure_initialized();
  if (!s_nvs_ready) {
    return ESP_ERR_INVALID_STATE;
  }

  uint8_t slot = index % PRESETS_COUNT;
  preset_nvs_blob_t blob;
  memset(&blob, 0, sizeof(blob));
  blob.magic = PRESETS_NVS_MAGIC;
  blob.version = PRESETS_NVS_VERSION;
  presets_get_copy(slot, &blob.data);

  nvs_handle_t handle;
  esp_err_t err = nvs_open(PRESETS_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    return err;
  }

  char key[8];
  make_nvs_key(slot, key, sizeof(key));

  err = nvs_set_blob(handle, key, &blob, sizeof(blob));
  if (err == ESP_OK) {
    err = nvs_commit(handle);
  }
  nvs_close(handle);

  if (err == ESP_OK) {
    ESP_LOGI(TAG, "Saved preset %u (%s) to NVS", (unsigned)slot,
             blob.data.name);
  }
  return err;
}

esp_err_t presets_save_all(void) {
  ensure_initialized();
  if (!s_nvs_ready) {
    return ESP_ERR_INVALID_STATE;
  }

  nvs_handle_t handle;
  esp_err_t err = nvs_open(PRESETS_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    return err;
  }

  for (uint8_t i = 0; i < PRESETS_COUNT; i++) {
    preset_nvs_blob_t blob;
    memset(&blob, 0, sizeof(blob));
    blob.magic = PRESETS_NVS_MAGIC;
    blob.version = PRESETS_NVS_VERSION;
    presets_get_copy(i, &blob.data);

    char key[8];
    make_nvs_key(i, key, sizeof(key));

    err = nvs_set_blob(handle, key, &blob, sizeof(blob));
    if (err != ESP_OK) {
      nvs_close(handle);
      return err;
    }
  }

  err = nvs_commit(handle);
  nvs_close(handle);

  if (err == ESP_OK) {
    ESP_LOGI(TAG, "Saved all %u presets to NVS", (unsigned)PRESETS_COUNT);
  }
  return err;
}

esp_err_t presets_reset(uint8_t index) {
  ensure_initialized();

  uint8_t slot = index % PRESETS_COUNT;
  taskENTER_CRITICAL(&s_presets_mux);
  s_presets[slot] = FACTORY_PRESETS[slot];
  taskEXIT_CRITICAL(&s_presets_mux);

  if (!s_nvs_ready) {
    return ESP_OK;
  }

  nvs_handle_t handle;
  esp_err_t err = nvs_open(PRESETS_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    return err;
  }

  char key[8];
  make_nvs_key(slot, key, sizeof(key));
  err = nvs_erase_key(handle, key);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    err = ESP_OK;
  } else if (err == ESP_OK) {
    err = nvs_commit(handle);
  }
  nvs_close(handle);

  ESP_LOGI(TAG, "Reset preset %u (%s) to factory default", (unsigned)slot,
           s_presets[slot].name);
  return err;
}

esp_err_t presets_reset_all(void) {
  ensure_initialized();

  taskENTER_CRITICAL(&s_presets_mux);
  memcpy(s_presets, FACTORY_PRESETS, sizeof(s_presets));
  taskEXIT_CRITICAL(&s_presets_mux);

  if (!s_nvs_ready) {
    return ESP_OK;
  }

  nvs_handle_t handle;
  esp_err_t err = nvs_open(PRESETS_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (err != ESP_OK) {
    return err;
  }

  err = nvs_erase_all(handle);
  if (err == ESP_OK) {
    err = nvs_set_u32(handle, PRESETS_NVS_KEY_HASH, PRESETS_BANK_HASH);
  }
  if (err == ESP_OK) {
    err = nvs_commit(handle);
  }
  nvs_close(handle);

  ESP_LOGI(TAG, "Reset all %u presets to factory defaults",
           (unsigned)PRESETS_COUNT);
  return err;
}
