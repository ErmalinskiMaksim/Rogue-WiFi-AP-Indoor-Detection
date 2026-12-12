#include "common.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_wifi_types.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "rom/ets_sys.h"
#include "esp_netif.h"
#include "esp_csi_gain_ctrl.h"

#include <stdlib.h>

#include "application_layer.h"
#include "conn_coordinator.h"
#include "wifi_radar.h"

/* Debug settings */
//#define CONFIG_WIFI_DEBUG

static const char *TAG = "WiFi";

#ifdef CONFIG_WIFI_DEBUG
#define WIFI_LOGI(...) ESP_LOGI(TAG, __VA_ARGS__)
#define WIFI_LOGW(...) ESP_LOGW(TAG, __VA_ARGS__)
#define WIFI_LOGE(...) ESP_LOGE(TAG, __VA_ARGS__)
#else
#define WIFI_LOGI(...) ((void)0)
#define WIFI_LOGW(...) ((void)0)
#define WIFI_LOGE(...) ((void)0)
#endif

/* Queue parameters */
#define REQUEST_QUEUE_LENGTH    4

/* CSI settings */
#define CONFIG_LESS_INTERFERENCE_CHANNEL    11
#define CONFIG_FORCE_GAIN                   0
#define CONFIG_WIFI_BANDWIDTH               WIFI_BW40
#define CONFIG_GAIN_CONTROL                 1
#define CSI_POOL_SIZE                       16

/* WiFi snapshot scan settings */
#define MAX_PASSIVE_DWELL_TIME_MS           1000
#define MAX_ACTIVE_DWELL_TIME_MS            1000
#define MIN_ACTIVE_DWELL_TIME_FLOOR_MS      60
#define MIN_ACTIVE_DWELL_TIME_CEILING_MS    120
#define SNAPSHOT_POOL_SIZE                  2

/* MGMT settings */
#define MGMT_POOL_SIZE                      16
#define MGMT_QUEUE_LENGTH                   MGMT_POOL_SIZE

/* WiFi event handler */
static void wifi_ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data);

/* Initialisation */
static esp_err_t csi_pool_init(void);
static esp_err_t snapshot_pool_init(void);
static esp_err_t mgmt_pool_init(void);
static void initialise_wifi(void);
static void wifi_csi_init(void);
static void wifi_mgmt_init(void);

/* Request handling */
static void handle_wifi_requests(wifi_req_t *req);

/* CSI related */
static void wifi_csi_rx_cb(void *ctx, wifi_csi_info_t *info);
static esp_err_t wifi_send_csi(wifi_csi_measurement_t *info);
#if CONFIG_GAIN_CONTROL
static float adjust_csi_gain(wifi_pkt_rx_ctrl_t *rx_ctrl);
#endif

/* Scanning related */
static esp_err_t make_wifi_scan_config(wifi_snapshot_config_t *in,
        wifi_scan_config_t *out);
static esp_err_t perform_wifi_snapshot(wifi_scan_config_t *cfg);
static esp_err_t wifi_send_snapshot(wifi_snapshot_t *snapshot);

/* MGMT related */
static void wifi_mgmt_rx_cb(void *buf, wifi_promiscuous_pkt_type_t type);
static esp_err_t wifi_send_mgmt(wifi_mgmt_measurement_t *sample);
static wifi_mgmt_type_t wifi_mgmt_get_type(uint8_t subtype);
static void wifi_mgmt_parse_ies(const uint8_t *ies, size_t len, wifi_mgmt_measurement_t *sample);

/* Application layer interaction queues */
QueueHandle_t wifi_req_queue;
QueueHandle_t wifi_snapshot_queue;
QueueHandle_t wifi_csi_queue;
QueueHandle_t wifi_mgmt_queue;

/* CSI pool and its queue */
wifi_csi_measurement_t csi_pool[CSI_POOL_SIZE];
static QueueHandle_t csi_free_queue;

/* WiFi snapshot pool and its queue */
wifi_snapshot_t snapshot_pool[SNAPSHOT_POOL_SIZE];
static QueueHandle_t snapshot_free_queue;

/* MGMT pool and its queue */
static QueueHandle_t mgmt_free_queue;
static wifi_mgmt_measurement_t mgmt_pool[MGMT_POOL_SIZE];

/* Handles ESP wifi and IP events. Converts them to logical events
 * and sends to the connection coordinator
 * */
static void wifi_ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        if (event_id == WIFI_EVENT_STA_CONNECTED) {
            if (conn_send_evt(CONN_EVT_WIFI_CONNECTED) != ESP_OK) {
                // TODO
            }
        } else if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
            if (conn_send_evt(CONN_EVT_WIFI_DISCONNECTED) != ESP_OK) {
                // TODO
            }
        }
    } else if (event_base == IP_EVENT) {
        if (event_id == IP_EVENT_STA_GOT_IP) {
            if (conn_send_evt(CONN_EVT_GOT_IP) != ESP_OK) {
                // TODO
            }
        }
    }
}

/* Main initialisation routine */
esp_err_t wifi_server_init(void)
{
    static bool initialized = false;

    if (initialized) {
        WIFI_LOGW("Already initialised\n");
        return ESP_FAIL;
    }

    wifi_req_queue = xQueueCreate(
        REQUEST_QUEUE_LENGTH,
        sizeof(wifi_req_t));

    wifi_snapshot_queue = xQueueCreate(
        SNAPSHOT_POOL_SIZE,
        sizeof(wifi_snapshot_t *));

    wifi_csi_queue = xQueueCreate(
        CSI_POOL_SIZE,
        sizeof(wifi_csi_measurement_t *));

    wifi_mgmt_queue = xQueueCreate(
        MGMT_QUEUE_LENGTH,
        sizeof(wifi_mgmt_measurement_t *)
    );

    if (wifi_req_queue == NULL ||
        wifi_snapshot_queue == NULL ||
        wifi_csi_queue == NULL ||
        wifi_mgmt_queue == NULL) {
        WIFI_LOGE("Queues failed to initialise\n");
        // TODO
        return ESP_FAIL;
    }

    if (csi_pool_init() != ESP_OK) {
        vQueueDelete(wifi_req_queue);
        vQueueDelete(wifi_snapshot_queue);
        vQueueDelete(wifi_csi_queue);
        vQueueDelete(wifi_mgmt_queue);
        return ESP_FAIL;
    }

    if (snapshot_pool_init() != ESP_OK) {
        vQueueDelete(wifi_req_queue);
        vQueueDelete(wifi_snapshot_queue);
        vQueueDelete(wifi_csi_queue);
        vQueueDelete(wifi_mgmt_queue);
        vQueueDelete(csi_free_queue);
        return ESP_FAIL;
    }

    if (mgmt_pool_init() != ESP_OK) {
        vQueueDelete(wifi_req_queue);
        vQueueDelete(wifi_snapshot_queue);
        vQueueDelete(wifi_csi_queue);
        vQueueDelete(wifi_mgmt_queue);
        vQueueDelete(csi_free_queue);
        vQueueDelete(snapshot_free_queue);
        return ESP_FAIL;
    }

    initialise_wifi();
    wifi_csi_init();
    wifi_mgmt_init();
    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
    WIFI_LOGI("Promiscuous mode set\n");

    initialized = true;
    return ESP_OK;
}

esp_err_t wifi_server_free_csi_queue(void)
{
    wifi_csi_measurement_t *sample = NULL;

    while (xQueueReceive(wifi_csi_queue, &sample, 0) == pdTRUE) {
        if (sample) {
            esp_err_t err = wifi_server_free_csi_sample(sample);

            if (err != ESP_OK) {
                return err;
            }
        } else {
            return ESP_FAIL;
        }
    }
    return ESP_OK;
}

/* Returns a CSI sample back to the ring buffer */
esp_err_t wifi_server_free_csi_sample(wifi_csi_measurement_t *sample)
{
    if (xQueueSend(csi_free_queue, &sample, 0) == pdTRUE)
        return ESP_OK;
    return ESP_FAIL;
}

/* Initialises a memory pool dedicated to CSI readings */
static esp_err_t csi_pool_init(void)
{
    csi_free_queue = xQueueCreate(CSI_POOL_SIZE,
        sizeof(wifi_csi_measurement_t *));

    if (!csi_free_queue) {
        return ESP_ERR_NO_MEM;
    }

    for (size_t i = 0; i < CSI_POOL_SIZE; i++) {
        wifi_csi_measurement_t *p = &csi_pool[i];

        if (xQueueSend(csi_free_queue, &p, 0) != pdTRUE) {
            vQueueDelete(csi_free_queue);
            csi_free_queue = NULL;
            return ESP_FAIL;
        }
    }

    return ESP_OK;
}

/* Returns a WiFi snapshot back to the ring buffer */
esp_err_t wifi_server_free_snapshot(wifi_snapshot_t *snapshot)
{
    if (xQueueSend(snapshot_free_queue, &snapshot, 0) == pdTRUE)
        return ESP_OK;
    return ESP_FAIL;
}

esp_err_t wifi_server_free_snapshot_queue(void)
{
    wifi_snapshot_t *snapshot = NULL;

    while (xQueueReceive(wifi_snapshot_queue, &snapshot, 0) == pdTRUE) {
        if (snapshot) {
            esp_err_t err = wifi_server_free_snapshot(snapshot);

            if (err != ESP_OK) {
                return err;
            }
        } else {
            return ESP_FAIL;
        }
    }

    return ESP_OK;
}

/* Initialises a memory pool dedictaed to snapshots */
static esp_err_t snapshot_pool_init(void)
{
    snapshot_free_queue = xQueueCreate(SNAPSHOT_POOL_SIZE, 
            sizeof(wifi_snapshot_t *));

    if (!snapshot_free_queue) {
        return ESP_ERR_NO_MEM;
    }

    for (size_t i = 0; i < SNAPSHOT_POOL_SIZE; i++) {
        wifi_snapshot_t *p = &snapshot_pool[i];

        if (xQueueSend(snapshot_free_queue, &p, 0) != pdTRUE) {
            vQueueDelete(snapshot_free_queue);
            snapshot_free_queue = NULL;
            return ESP_FAIL;
        }
    }

    return ESP_OK;
}

/* Returns an MGMT structure back to the ring buffer */
esp_err_t wifi_server_free_mgmt_sample(wifi_mgmt_measurement_t *sample)
{
    if (sample == NULL || mgmt_free_queue == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xQueueSend(mgmt_free_queue, &sample, 0) == pdTRUE) {
        return ESP_OK;
    }

    return ESP_FAIL;
}

esp_err_t wifi_server_free_mgmt_queue(void)
{
    wifi_mgmt_measurement_t *sample = NULL;

    while (xQueueReceive(wifi_mgmt_queue, &sample, 0) == pdTRUE) {

        if (sample == NULL) {
            return ESP_FAIL;
        }

        esp_err_t err = wifi_server_free_mgmt_sample(sample);

        if (err != ESP_OK) {
            return err;
        }
    }

    return ESP_OK;
}


/* Initialises a memory pool dedictaed to MGMT */
static esp_err_t mgmt_pool_init(void)
{
    mgmt_free_queue = xQueueCreate(MGMT_POOL_SIZE,
        sizeof(wifi_mgmt_measurement_t *));

    if (mgmt_free_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    for (size_t i = 0; i < MGMT_POOL_SIZE; i++) {

        wifi_mgmt_measurement_t *p = &mgmt_pool[i];

        if (xQueueSend(mgmt_free_queue, &p, 0) != pdTRUE) {

            vQueueDelete(mgmt_free_queue);
            mgmt_free_queue = NULL;

            return ESP_FAIL;
        }
    }

    return ESP_OK;
}

/* WiFi initialization */
static void initialise_wifi(void)
{
    WIFI_LOGI("Starting initialisation\n");
    ESP_ERROR_CHECK(esp_netif_init());
    WIFI_LOGI("Network interface initialised\n");
    //s_ftm_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    WIFI_LOGI("WiFi event loop created\n");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    WIFI_LOGI("WiFi initialised with default settings\n");

    esp_event_handler_instance_t instance_wifi_id;
    esp_event_handler_instance_t instance_ip_id;
    // esp_event_handler_instance_t instance_ftm_id;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_ip_event_handler,
                                                        NULL,
                                                        &instance_wifi_id));
    WIFI_LOGI("WiFi event handler registred\n");
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_ip_event_handler,
                                                        NULL,
                                                        &instance_ip_id));
    WIFI_LOGI("IP event handler registred\n");
    // ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
    //                                                     ESP_EVENT_ANY_ID,
    //                                                     &ftm_event_handler,
    //                                                     NULL,
    //                                                     &instance_ftm_id));
    WIFI_LOGI("FTM event handler registred\n");

    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM) );
    WIFI_LOGI("WiFi storage set to RAM\n");

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    WIFI_LOGI("WiFi mode set to STA\n");
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, CONFIG_WIFI_BANDWIDTH));
    WIFI_LOGI("Bandwidth set\n");
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_channel(CONFIG_LESS_INTERFERENCE_CHANNEL, WIFI_SECOND_CHAN_BELOW));

    WIFI_LOGI("Channel set\n");
    WIFI_LOGI("WiFi initialisation complete\n");
}

/* Main WiFi resource owner that servers application requests */
void wifi_server_run(void *arg)
{
    wifi_req_t req;
    while (1) {
        if (xQueueReceive(wifi_req_queue, &req, portMAX_DELAY)
                == pdTRUE) {
            handle_wifi_requests(&req);        
        }
    }

    vTaskDelete(NULL);
}

esp_err_t wifi_server_send_request(wifi_req_t *req)
{
    if (req == NULL || wifi_req_queue == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xQueueSend(wifi_req_queue, req, 0) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

/* Main request handling procedure */
static void handle_wifi_requests(wifi_req_t *req)
{
    if (req == NULL)
        return;

    switch(req->type) {
        case WIFI_SNAPSHOT_REQUEST:
            wifi_scan_config_t cfg = {0};
            if (make_wifi_scan_config(
                        &req->config.snapshot, &cfg) == ESP_OK) { 
                perform_wifi_snapshot(&cfg);
            }
            break;
        case WIFI_FTM_INITIATOR_REQUEST:
            break;
        case WIFI_FTM_RESPONDER_REQUEST:
            break;
        default:
            break;
    }
}

/* CSI initialization */
static void wifi_csi_init(void)
{
    WIFI_LOGI("Starting CSI initialisation\n");

    /* default config */
    wifi_csi_config_t csi_config = {
        .lltf_en           = true,
        .htltf_en          = true,
        .stbc_htltf2_en    = true,
        .ltf_merge_en      = true,
        .channel_filter_en = true,
        .manu_scale        = false,
        .shift             = false,
    };

    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi_config));
    WIFI_LOGI("CSI configured\n");
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(wifi_csi_rx_cb, NULL));
    WIFI_LOGI("CSI callback registered\n");
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));
    WIFI_LOGI("CSI enabled\n");
}

/* Main CSI gathering callback. It's invoked whenever a CSI 
 * packet is captured by ESP wifi driver. It is capable of 
 * capturing CSI during a blocking wifi scan 
 * */
static void wifi_csi_rx_cb(void *ctx, wifi_csi_info_t *info)
{
    static uint64_t id = 0;

    if (!info || !info->buf || info->len > CONFIG_CSI_MAX_LEN) {
        WIFI_LOGE("CSI buffer is corrupted\n");
        return;
    }

    wifi_csi_measurement_t *sample = NULL;
    if (xQueueReceive(csi_free_queue, &sample, 0) != pdTRUE) {
        WIFI_LOGE("CSI pool is not available\n");
        return;
    }
    sample->timestamp_us = info->rx_ctrl.timestamp;
    sample->id = id++;
    sample->metadata = info->rx_ctrl;
    sample->len = info->len;
    memcpy(sample->data, info->buf, info->len);
    memcpy(sample->mac, info->mac, sizeof(info->mac));

#if CONFIG_GAIN_CONTROL
    sample->compensation_gain = adjust_csi_gain(&info->rx_ctrl);
#endif

    wifi_send_csi(sample);
}

#if CONFIG_GAIN_CONTROL
/* Optional gain control for CSI */
static float adjust_csi_gain(wifi_pkt_rx_ctrl_t *rx_ctrl)
{
    if (!rx_ctrl) {
        WIFI_LOGE("Empty metadata\n");
        return 0.0f;
    }

    float compensate_gain = 1.0f;
    static uint32_t count = 0;
    static uint8_t agc_gain = 0;
    static int8_t fft_gain = 0;
    static uint8_t agc_gain_baseline = 0;
    static int8_t fft_gain_baseline = 0;

    esp_csi_gain_ctrl_get_rx_gain(rx_ctrl, &agc_gain, &fft_gain);
    if (count < 100) {
        esp_csi_gain_ctrl_record_rx_gain(agc_gain, fft_gain);
    } else if (count == 100) {
        esp_csi_gain_ctrl_get_rx_gain_baseline(&agc_gain_baseline, &fft_gain_baseline);
#if CONFIG_FORCE_GAIN
        esp_csi_gain_ctrl_set_rx_force_gain(agc_gain_baseline, fft_gain_baseline);
        WIFI_LOGI("fft_force %d, agc_force %d", fft_gain_baseline, agc_gain_baseline);
#endif
    }
    esp_csi_gain_ctrl_get_gain_compensation(&compensate_gain, agc_gain, fft_gain);
    WIFI_LOGI("compensate_gain %f, agc_gain %d, fft_gain %d", compensate_gain, agc_gain, fft_gain);
    count++; // TODO overflow
    return compensate_gain;
}
#endif

/* CSI sending procedure that temporarely acquires the 
 * ownership of CSI data and transfers it to the consumer
 * */
static esp_err_t wifi_send_csi(wifi_csi_measurement_t *sample)
{
    if (!sample) {
        WIFI_LOGE("CSI sample is empty\n");
        return ESP_ERR_INVALID_ARG;
    }

    if (xQueueSend(wifi_csi_queue, &sample, 0) != pdTRUE) {
        WIFI_LOGE("CSI delivery failed\n");
        wifi_server_free_csi_sample(sample);
        return ESP_FAIL;
    }

    return ESP_OK;
}

/* Transforms an application config into ESP-IDF config */
static esp_err_t make_wifi_scan_config(wifi_snapshot_config_t *in,
        wifi_scan_config_t *out)
{
    if (in == NULL) {
        WIFI_LOGE("Received snapshot config is corrupted\n");
        return ESP_FAIL;
    }

    out->show_hidden = true;
    out->channel = in->channel;

    if (in->active_scan) {
        out->scan_type = WIFI_SCAN_TYPE_ACTIVE;
        out->scan_time.active.min = 
            MIN(MAX(in->dwell_time_ms,
                MIN_ACTIVE_DWELL_TIME_FLOOR_MS),
                    MIN_ACTIVE_DWELL_TIME_CEILING_MS);
        out->scan_time.active.max = MAX_ACTIVE_DWELL_TIME_MS;
    } else {
        out->scan_type = WIFI_SCAN_TYPE_PASSIVE;
        out->scan_time.passive = 
            MIN(in->dwell_time_ms, MAX_PASSIVE_DWELL_TIME_MS);
    }

    WIFI_LOGI("Snapshot config converted\n");
    return ESP_OK;
}

/* Performs a wifi scan */
static esp_err_t perform_wifi_snapshot(wifi_scan_config_t *cfg)
{
    static uint64_t id = 0;
    // TODO set home channel dwell time
    esp_err_t err = esp_wifi_scan_start(cfg, true);
    int64_t end_us = esp_timer_get_time();

    if (err != ESP_OK) {
        WIFI_LOGE("Scanning failed\n");
        return err;
    }

    uint16_t ap_count = 0;
    err = esp_wifi_scan_get_ap_num(&ap_count);
    if (err != ESP_OK) {
        WIFI_LOGE("Failed to get AP number\n");
        esp_wifi_clear_ap_list();
        return err;
    }
    ap_count = MIN(ap_count, CONFIG_MAX_AP_NUMBER);

    wifi_snapshot_t *snapshot = NULL;
    if (xQueueReceive(snapshot_free_queue, &snapshot, 0) != pdTRUE) {
        WIFI_LOGE("Snapshot pool is not available\n");
        esp_wifi_clear_ap_list();
        return ESP_FAIL;
    }

    if (ap_count > 0) {
        err = esp_wifi_scan_get_ap_records(&ap_count, snapshot->records);
        if (err != ESP_OK) {
            WIFI_LOGE("Failed to get AP list\n");
            wifi_server_free_snapshot(snapshot);
            return err;
        }
    } else {
        WIFI_LOGI("No APs detected\n");
        esp_wifi_clear_ap_list();
    } 
    
    snapshot->id = id++;
    snapshot->timestamp_us = end_us;
    snapshot->count = ap_count;

    return wifi_send_snapshot(snapshot);
}

/* Snapshot sending procedure that temporarely acquires 
 * the ownership of a snapshot and transfers it to the 
 * consumer
 * */
static esp_err_t wifi_send_snapshot(wifi_snapshot_t *snapshot)
{
    if (xQueueSend(wifi_snapshot_queue, &snapshot,
                   pdMS_TO_TICKS(1000)) != pdTRUE) {
        WIFI_LOGE("Snapshot delivery timed out");
        wifi_server_free_snapshot(snapshot);
        return ESP_ERR_TIMEOUT;
    }

    WIFI_LOGI("Snapshot successfully sent out\n");
    return ESP_OK;
}

static void wifi_mgmt_init(void)
{
    ESP_ERROR_CHECK(esp_wifi_set_promiscuous_rx_cb(wifi_mgmt_rx_cb));
}

static void wifi_mgmt_rx_cb(void *buf, wifi_promiscuous_pkt_type_t type)
{
    static uint64_t id = 0;

    if (buf == NULL || type != WIFI_PKT_MGMT) {
        return;
    }

    const wifi_promiscuous_pkt_t *packet = (const wifi_promiscuous_pkt_t *)buf;

    const uint8_t *frame = packet->payload;

    uint16_t len = packet->rx_ctrl.sig_len;

    if (frame == NULL || len < 24 + 4) {
        return;
    }

    /* Frame control */
    uint16_t fc =
        (uint16_t)frame[0] |
        ((uint16_t)frame[1] << 8);

    uint8_t frame_type = (fc >> 2) & 0x03;
    uint8_t subtype = (fc >> 4) & 0x0F;

    if (frame_type != 0) {
        return;
    }

    wifi_mgmt_type_t mgmt_type = wifi_mgmt_get_type(subtype);

    /*
     * Only acquire buffers for frame types
     * that we intend to collect.
     */
    if (mgmt_type == WIFI_MGMT_OTHER) {
        return;
    }

    wifi_mgmt_measurement_t *sample = NULL;

    if (xQueueReceive(mgmt_free_queue, &sample, 0) != pdTRUE) {
        return;
    }

    memset(sample, 0, sizeof(*sample));

    /* Basic metadata */
    sample->id = id++;
    sample->timestamp_us = packet->rx_ctrl.timestamp;
    sample->type = mgmt_type;
    sample->rssi = packet->rx_ctrl.rssi;
    sample->channels = (packet->rx_ctrl.channel << 4)
        + packet->rx_ctrl.secondary_channel;
    sample->frame_control = fc;

    /* 802.11 address fields */
    memcpy(sample->receiver, frame + 4, 6);
    memcpy(sample->transmitter, frame + 10, 6);
    memcpy(sample->bssid, frame + 16, 6);

    /* Sequence number */
    uint16_t seq_ctrl =
        (uint16_t)frame[22] |
        ((uint16_t)frame[23] << 8);

    sample->sequence_number = seq_ctrl >> 4;

    /* Deauthentication/disassociation reason code */
    if (mgmt_type == WIFI_MGMT_DEAUTH ||
        mgmt_type == WIFI_MGMT_DISASSOC) {

        if (len >= 24 + 2 + 4) {

            sample->reason_code =
                (uint16_t)frame[24] |
                ((uint16_t)frame[25] << 8);
        }
    }

    /* Beacon and probe response information elements */
    else if (mgmt_type == WIFI_MGMT_BEACON ||
             mgmt_type == WIFI_MGMT_PROBE_RESP) {

        if (len >= 24 + 12 + 4) {

            wifi_mgmt_parse_ies(
                frame + 24 + 12,
                len - 24 - 12 - 4,
                sample
            );
        }

        sample->beacon_interval =
            (uint16_t)frame[32] |
            ((uint16_t)frame[33] << 8);
    }

    wifi_send_mgmt(sample);
}

/* MGMT sending procedure that temporarely acquires 
 * the ownership of a MGMT data and transfers it to the 
 * consumer
 * */
static esp_err_t wifi_send_mgmt(wifi_mgmt_measurement_t *sample)
{
    if (sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xQueueSend(wifi_mgmt_queue, &sample, 0) != pdTRUE) {

        wifi_server_free_mgmt_sample(sample);

        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

static void wifi_mgmt_parse_ies(
    const uint8_t *ies,
    size_t len,
    wifi_mgmt_measurement_t *sample)
{
    size_t offset = 0;

    while (offset + 2 <= len) {

        uint8_t element_id = ies[offset];
        uint8_t element_len = ies[offset + 1];

        offset += 2;

        if (element_len > len - offset) {
            break;
        }

        const uint8_t *element = &ies[offset];

        switch (element_id) {

            case 0: /* SSID */

                if (element_len <= WIFI_SSID_MAX_LEN) {

                    sample->ssid_len = element_len;

                    memcpy(
                        sample->ssid,
                        element,
                        element_len
                    );
                }

                break;

            case 48: /* RSN */

                sample->rsn_original_len = element_len;

                sample->rsn_len = MIN(
                    element_len,
                    WIFI_RSN_MAX_LEN
                );

                memcpy(
                    sample->rsn,
                    element,
                    sample->rsn_len
                );

                sample->rsn_truncated =
                    element_len > WIFI_RSN_MAX_LEN;

                break;
        }

        offset += element_len;
    }
}

static wifi_mgmt_type_t wifi_mgmt_get_type(uint8_t subtype)
{
    switch (subtype) {

        case 0:  return WIFI_MGMT_ASSOC_REQ;
        case 1:  return WIFI_MGMT_ASSOC_RESP;
        case 2:  return WIFI_MGMT_REASSOC_REQ;
        case 3:  return WIFI_MGMT_REASSOC_RESP;
        case 4:  return WIFI_MGMT_PROBE_REQ;
        case 5:  return WIFI_MGMT_PROBE_RESP;
        case 8:  return WIFI_MGMT_BEACON;
        case 10: return WIFI_MGMT_DISASSOC;
        case 11: return WIFI_MGMT_AUTH;
        case 12: return WIFI_MGMT_DEAUTH;
        case 13: return WIFI_MGMT_ACTION;
        default: return WIFI_MGMT_OTHER;
    }
}
