#include "ble_midi.h"

#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "sdkconfig.h"

static const char *TAG = "ble_midi";

#if defined(CONFIG_BT_ENABLED) && defined(CONFIG_BT_NIMBLE_ENABLED)

#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

// Déclaré dans le composant NimBLE store/config d'ESP-IDF
void ble_store_config_init(void);

// UUID standard BLE-MIDI (ordre little-endian requis par NimBLE)
// Service : 03B80E5A-EDE8-4B33-A751-6CE34EC4C700
static const ble_uuid128_t MIDI_SVC_UUID = BLE_UUID128_INIT(
    0x00, 0xc7, 0xc4, 0x4e, 0xe3, 0x6c, 0x51, 0xa7,
    0x33, 0x4b, 0xe8, 0xed, 0x5a, 0x0e, 0xb8, 0x03
);

// Caractéristique I/O : 7772E5DB-3868-4112-A1A9-F2669D106BF3
static const ble_uuid128_t MIDI_CHR_UUID = BLE_UUID128_INIT(
    0xf3, 0x6b, 0x10, 0x9d, 0x66, 0xf2, 0xa9, 0xa1,
    0x12, 0x41, 0x68, 0x38, 0xdb, 0xe5, 0x72, 0x77
);

static uint8_t  s_own_addr_type = 0;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_midi_chr_val_handle = 0;
static bool     s_connected = false;
static bool     s_notify_enabled = false;
static bool     s_initialized = false;

static void ble_midi_start_advertising(void);

static int ble_midi_chr_access(uint16_t conn_handle,
                               uint16_t attr_handle,
                               struct ble_gatt_access_ctxt *ctxt,
                               void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    switch (ctxt->op) {
        case BLE_GATT_ACCESS_OP_READ_CHR:
            // La spécification BLE-MIDI attend une réponse vide sur lecture initiale
            return 0;

        case BLE_GATT_ACCESS_OP_WRITE_CHR:
            // Accepte les paquets BLE-MIDI entrants (ex. horloge ou notes depuis macOS)
            return 0;

        default:
            return BLE_ATT_ERR_UNLIKELY;
    }
}

static const struct ble_gatt_svc_def MIDI_GATT_SVCS[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &MIDI_SVC_UUID.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &MIDI_CHR_UUID.u,
                .access_cb = ble_midi_chr_access,
                .flags = BLE_GATT_CHR_F_READ |
                         BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_WRITE_NO_RSP |
                         BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_midi_chr_val_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

static int ble_midi_gap_event(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            if (event->connect.status == 0) {
                s_conn_handle = event->connect.conn_handle;
                s_connected = true;
                s_notify_enabled = false;
                ESP_LOGI(TAG, "BLE-MIDI connected (handle=%u)", (unsigned)s_conn_handle);

                // Intervalle basse latence (7,5..20 ms) compatible macOS, Windows, iOS, Android et Linux
                struct ble_gap_upd_params upd = {
                    .itvl_min = 6,
                    .itvl_max = 16,
                    .latency = 0,
                    .supervision_timeout = 400,
                    .min_ce_len = 0,
                    .max_ce_len = 0,
                };
                ble_gap_update_params(s_conn_handle, &upd);
            } else {
                ESP_LOGW(TAG, "BLE-MIDI connect failed (status=%d), restarting adv",
                         event->connect.status);
                ble_midi_start_advertising();
            }
            return 0;

        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(TAG, "BLE-MIDI disconnected (reason=%d)", event->disconnect.reason);
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_connected = false;
            s_notify_enabled = false;
            ble_midi_start_advertising();
            return 0;

        case BLE_GAP_EVENT_ADV_COMPLETE:
            if (!s_connected) {
                ble_midi_start_advertising();
            }
            return 0;

        case BLE_GAP_EVENT_SUBSCRIBE:
            if (event->subscribe.attr_handle == s_midi_chr_val_handle) {
                s_notify_enabled = (event->subscribe.cur_notify != 0);
                ESP_LOGI(TAG, "BLE-MIDI notifications %s (reason=%u)",
                         s_notify_enabled ? "ENABLED" : "DISABLED",
                         (unsigned)event->subscribe.reason);
            }
            return 0;

        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(TAG, "BLE-MIDI MTU updated: %u", (unsigned)event->mtu.value);
            return 0;

        case BLE_GAP_EVENT_ENC_CHANGE:
            ESP_LOGI(TAG, "BLE-MIDI encryption status=%d", event->enc_change.status);
            return 0;

        case BLE_GAP_EVENT_REPEAT_PAIRING: {
            // Efface l'ancien appairage si l'hôte (macOS) tente de se ré-appairer
            struct ble_gap_conn_desc desc;
            if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
                ble_store_util_delete_peer(&desc.peer_id_addr);
            }
            return BLE_GAP_REPEAT_PAIRING_RETRY;
        }

        default:
            return 0;
    }
}

static void ble_midi_start_advertising(void)
{
    // Place l'UUID 128 bits du service MIDI dans la trame d'annonce (requis par macOS Audio MIDI Setup)
    struct ble_hs_adv_fields fields;
    memset(&fields, 0, sizeof(fields));
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = &MIDI_SVC_UUID;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_set_fields failed (rc=%d)", rc);
        return;
    }

    // Place le nom complet dans la réponse de scan (pour rester sous la limite des 31 octets)
    struct ble_hs_adv_fields rsp_fields;
    memset(&rsp_fields, 0, sizeof(rsp_fields));
    const char *name = ble_svc_gap_device_name();
    if (name != NULL) {
        rsp_fields.name = (const uint8_t *)name;
        rsp_fields.name_len = (uint8_t)strlen(name);
        rsp_fields.name_is_complete = 1;
    }

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_rsp_set_fields failed (rc=%d)", rc);
        return;
    }

    struct ble_gap_adv_params adv_params;
    memset(&adv_params, 0, sizeof(adv_params));
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, ble_midi_gap_event, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gap_adv_start failed (rc=%d)", rc);
    } else {
        ESP_LOGI(TAG, "BLE-MIDI advertising as '%s'", name ? name : "ESP32 Synth");
    }
}

static void ble_midi_on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE host reset (reason=%d)", reason);
}

static void ble_midi_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_util_ensure_addr failed (rc=%d)", rc);
        return;
    }

    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed (rc=%d)", rc);
        return;
    }

    ble_midi_start_advertising();
}

static void ble_midi_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static esp_err_t ble_midi_send_3bytes(uint8_t status, uint8_t data1, uint8_t data2)
{
    if (!s_connected || !s_notify_enabled || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return ESP_ERR_INVALID_STATE;
    }

    // Trame BLE-MIDI 1.0 : [Header] [Timestamp] [Status] [Data1] [Data2]
    uint32_t ts_ms = (uint32_t)((esp_timer_get_time() / 1000LL) & 0x1FFFLL);
    uint8_t packet[5] = {
        (uint8_t)(0x80U | ((ts_ms >> 7) & 0x3FU)),
        (uint8_t)(0x80U | (ts_ms & 0x7FU)),
        status,
        (uint8_t)(data1 & 0x7FU),
        (uint8_t)(data2 & 0x7FU),
    };

    struct os_mbuf *om = ble_hs_mbuf_from_flat(packet, sizeof(packet));
    if (om == NULL) {
        return ESP_ERR_NO_MEM;
    }

    int rc = ble_gatts_notify_custom(s_conn_handle, s_midi_chr_val_handle, om);
    return (rc == 0) ? ESP_OK : ESP_FAIL;
}

esp_err_t ble_midi_init(const char *device_name)
{
    if (s_initialized) {
        return ESP_OK;
    }

    const char *name = (device_name != NULL && device_name[0] != '\0')
                           ? device_name
                           : "ESP32 Synth";

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init failed (%s)", esp_err_to_name(err));
        return err;
    }

    ble_hs_cfg.reset_cb = ble_midi_on_reset;
    ble_hs_cfg.sync_cb = ble_midi_on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    // Sécurité "Just Works" + bonding (compatibilité macOS, Windows, iOS, Android et Linux)
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(MIDI_GATT_SVCS);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_count_cfg failed (rc=%d)", rc);
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(MIDI_GATT_SVCS);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_gatts_add_svcs failed (rc=%d)", rc);
        return ESP_FAIL;
    }

    ble_svc_gap_device_name_set(name);
    ble_store_config_init();

    nimble_port_freertos_init(ble_midi_host_task);
    s_initialized = true;
    return ESP_OK;
}

bool ble_midi_is_connected(void)
{
    return s_connected && s_notify_enabled;
}

esp_err_t ble_midi_send_note_on(uint8_t channel, uint8_t note, uint8_t velocity)
{
    uint8_t status = (uint8_t)(0x90U | (channel & 0x0FU));
    return ble_midi_send_3bytes(status, note, velocity);
}

esp_err_t ble_midi_send_note_off(uint8_t channel, uint8_t note, uint8_t velocity)
{
    uint8_t status = (uint8_t)(0x80U | (channel & 0x0FU));
    return ble_midi_send_3bytes(status, note, velocity);
}

esp_err_t ble_midi_send_cc(uint8_t channel, uint8_t controller, uint8_t value)
{
    uint8_t status = (uint8_t)(0xB0U | (channel & 0x0FU));
    return ble_midi_send_3bytes(status, controller, value);
}

esp_err_t ble_midi_send_all_notes_off(uint8_t channel)
{
    return ble_midi_send_cc(channel, 123, 0);
}

#else

// Repli si CONFIG_BT_ENABLED / CONFIG_BT_NIMBLE_ENABLED ne sont pas actifs dans sdkconfig
esp_err_t ble_midi_init(const char *device_name)
{
    (void)device_name;
    ESP_LOGW(TAG, "BLE-MIDI disabled in sdkconfig (enable CONFIG_BT_ENABLED and CONFIG_BT_NIMBLE_ENABLED)");
    return ESP_ERR_NOT_SUPPORTED;
}

bool ble_midi_is_connected(void)
{
    return false;
}

esp_err_t ble_midi_send_note_on(uint8_t channel, uint8_t note, uint8_t velocity)
{
    (void)channel;
    (void)note;
    (void)velocity;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t ble_midi_send_note_off(uint8_t channel, uint8_t note, uint8_t velocity)
{
    (void)channel;
    (void)note;
    (void)velocity;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t ble_midi_send_cc(uint8_t channel, uint8_t controller, uint8_t value)
{
    (void)channel;
    (void)controller;
    (void)value;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t ble_midi_send_all_notes_off(uint8_t channel)
{
    (void)channel;
    return ESP_ERR_NOT_SUPPORTED;
}

#endif
