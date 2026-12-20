#include "audio_out.h"

#include "esp_idf_version.h"

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
// ---------------------------------------------------------------------------
// ESP-IDF v5+ : pilote natif DAC DMA continu (DAC_CHAN_0 = GPIO 25)
// ---------------------------------------------------------------------------
#include "driver/dac_continuous.h"

static dac_continuous_handle_t s_dac_handle = NULL;

esp_err_t audio_out_init(uint32_t sample_rate_hz, size_t block_samples)
{
    dac_continuous_config_t cfg = {
        .chan_mask = DAC_CHANNEL_MASK_CH0, // GPIO 25 (DAC1 -> amplificateur LM386)
        .desc_num = 4,
        .buf_size = (block_samples < 32) ? 32 : block_samples,
        .freq_hz = sample_rate_hz,
        .offset = 0,                       // 8 bits non signés [0..255]
        .clk_src = DAC_DIGI_CLK_SRC_DEFAULT,
        .chan_mode = DAC_CHANNEL_MODE_SIMUL,
    };

    esp_err_t err = dac_continuous_new_channels(&cfg, &s_dac_handle);
    if (err != ESP_OK) {
        return err;
    }

    return dac_continuous_enable(s_dac_handle);
}

esp_err_t audio_out_write_u8(const uint8_t *samples, size_t count)
{
    if (s_dac_handle == NULL || samples == NULL || count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t loaded = 0;
    return dac_continuous_write(s_dac_handle, (uint8_t *)samples, count, &loaded, 1000);
}

#else
// ---------------------------------------------------------------------------
// ESP-IDF v4.x : ancien pilote I2S DAC intégré (canal DROIT = DAC1 = GPIO 25)
// ---------------------------------------------------------------------------
#include "freertos/FreeRTOS.h"
#include "driver/i2s.h"
#include "driver/dac.h"

#define I2S_PORT            I2S_NUM_0
#define MAX_CHUNK_SAMPLES   256

esp_err_t audio_out_init(uint32_t sample_rate_hz, size_t block_samples)
{
    i2s_config_t cfg = {
        .mode = I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_DAC_BUILT_IN,
        .sample_rate = (int)sample_rate_hz,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_RIGHT,
        .communication_format = I2S_COMM_FORMAT_STAND_MSB,
        .intr_alloc_flags = 0,
        .dma_buf_count = 4,
        .dma_buf_len = (int)((block_samples < 32) ? 32 : block_samples),
        .use_apll = false,
        .tx_desc_auto_clear = true,
        .fixed_mclk = 0,
    };

    esp_err_t err = i2s_driver_install(I2S_PORT, &cfg, 0, NULL);
    if (err != ESP_OK) {
        return err;
    }

    return i2s_set_dac_mode(I2S_DAC_CHANNEL_RIGHT_EN); // DAC1 = GPIO 25
}

esp_err_t audio_out_write_u8(const uint8_t *samples, size_t count)
{
    if (samples == NULL || count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t buf[MAX_CHUNK_SAMPLES];
    size_t offset = 0;

    while (offset < count) {
        size_t chunk = count - offset;
        if (chunk > MAX_CHUNK_SAMPLES) {
            chunk = MAX_CHUNK_SAMPLES;
        }
        for (size_t i = 0; i < chunk; i++) {
            buf[i] = ((uint16_t)samples[offset + i]) << 8;
        }
        size_t written = 0;
        esp_err_t err = i2s_write(I2S_PORT, buf, chunk * sizeof(uint16_t), &written, portMAX_DELAY);
        if (err != ESP_OK) {
            return err;
        }
        offset += chunk;
    }

    return ESP_OK;
}
#endif
