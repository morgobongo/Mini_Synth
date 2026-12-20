#include "audio_out.h"

#include "driver/dac_continuous.h"

static dac_continuous_handle_t s_dac_handle = NULL;

esp_err_t audio_out_init(uint32_t sample_rate_hz, size_t block_samples)
{
    dac_continuous_config_t cfg = {
        .chan_mask = DAC_CHANNEL_MASK_CH0, // GPIO 25 (DAC1)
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
