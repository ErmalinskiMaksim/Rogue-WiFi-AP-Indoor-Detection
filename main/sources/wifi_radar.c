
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
#include "wifi_radar.h"
/*
wifi_config_t g_ap_config = {
    .ap.max_connection = 4,
    .ap.authmode = WIFI_AUTH_WPA2_PSK,
    .ap.ftm_responder = true
};

static consthingt char *TAG_STA = "ftm_station";
static const char *TAG_AP = "ftm_ap";

static EventGroupHandle_t s_ftm_event_group;
static const int FTM_REPORT_BIT = BIT0;
static const int FTM_FAILURE_BIT = BIT1;
static uint8_t s_ftm_report_num_entries;
static uint32_t s_rtt_est, s_dist_est;
static bool s_ap_started;

const int g_report_lvl =
#ifdef CONFIG_ESP_FTM_REPORT_SHOW_DIAG
    BIT0 |
#endif
#ifdef CONFIG_ESP_FTM_REPORT_SHOW_RTT
    BIT1 |
#endif
#ifdef CONFIG_ESP_FTM_REPORT_SHOW_T1T2T3T4
    BIT2 |
#endif
#ifdef CONFIG_ESP_FTM_REPORT_SHOW_RSSI
    BIT3 |
#endif
0;
*/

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

/* FTM settings */
#define ETH_ALEN 6
#define DEFAULT_WAIT_TIME_MS        (10 * 1000)
#define MAX_FTM_BURSTS          8
#define DEFAULT_AP_CHANNEL      1
#define DEFAULT_AP_BANDWIDTH    20

/* WiFi event handler */
static void wifi_ip_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data);

/* Initialisation */
static esp_err_t csi_pool_init(void);
static esp_err_t snapshot_pool_init(void);
static void initialise_wifi(void);
static void wifi_csi_init(void);

/* Request handling */
static void handle_wifi_requests(wifi_req_t *req);

/* CSI related */
static void wifi_csi_rx_cb(void *ctx, wifi_csi_info_t *info);
static esp_err_t wifi_send_csi(wifi_csi_info_t *info);
#if CONFIG_GAIN_CONTROL
static void adjust_csi_gain(void);
#endif

/* Scanning related */
static esp_err_t make_wifi_scan_config(wifi_snapshot_config_t *in,
        wifi_scan_config_t *out);
static esp_err_t perform_wifi_snapshot(wifi_scan_config_t *cfg);
static esp_err_t wifi_send_snapshot(wifi_snapshot_t *snapshot);

/* Application layer interaction queues */
QueueHandle_t wifi_req_queue;
QueueHandle_t wifi_snapshot_queue;
QueueHandle_t wifi_csi_queue;

/* CSI pool and its queue */
wifi_csi_measurement_t csi_pool[CSI_POOL_SIZE];
static QueueHandle_t csi_free_queue;

/* WiFi snapshot pool and its queue */
wifi_snapshot_t snapshot_pool[SNAPSHOT_POOL_SIZE];
static QueueHandle_t snapshot_free_queue;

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
void wifi_server_init(void)
{
    static bool initialized = false;

    if (initialized) {
        WIFI_LOGW("Already initialised\n");
        return;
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

    if (wifi_req_queue == NULL ||
        wifi_snapshot_queue == NULL ||
        wifi_csi_queue == NULL) {
        WIFI_LOGE("Queues failed to initialise\n");
        // TODO
        return;
    }

    if (csi_pool_init() != ESP_OK) {
        vQueueDelete(wifi_req_queue);
        vQueueDelete(wifi_snapshot_queue);
        vQueueDelete(wifi_csi_queue);
        return;
    }

    if (snapshot_pool_init() != ESP_OK) {
        vQueueDelete(wifi_req_queue);
        vQueueDelete(wifi_snapshot_queue);
        vQueueDelete(wifi_csi_queue);
        vQueueDelete(csi_free_queue);
        return;
    }

    initialise_wifi();
    wifi_csi_init();

    initialized = true;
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

/* WiFi initialization */
static void initialise_wifi(void)
{
    WIFI_LOGI("Starting initialisation\n");
    ESP_ERROR_CHECK(esp_netif_init());
    WIFI_LOGI("Network interface initialised\n");
    s_ftm_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    WIFI_LOGI("WiFi event loop created\n");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    WIFI_LOGI("WiFi initialised with default settings\n");

    esp_event_handler_instance_t instance_wifi_id;
    esp_event_handler_instance_t instance_ip_id;
    esp_event_handler_instance_t instance_ftm_id;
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
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &ftm_event_handler,
                                                        NULL,
                                                        &instance_ftm_id));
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

/* Main request handling procedure */
static void handle_wifi_requests(wifi_req_t *req)
{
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

    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
    WIFI_LOGI("Promiscuous mode set\n");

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

    if (!info || !info->buf || info->len > CSI_MAX_LEN) {
        WIFI_LOGE("CSI buffer is corrupted\n");
        return;
    }

    wifi_csi_measurement_t *sample = NULL;
    if (xQueueReceive(csi_free_queue, &sample, 0) != pdTRUE) {
        WIFI_LOGE("CSI pool is not available\n");
        return;
    }
    sample->timestamp_us = esp_timer_get_time();
    sample->id = id++;
    sample->metadata = info->rx_ctrl;
    sample->len = info->len;
    memcpy(sample->buf, info->buf, info->len);

#if CONFIG_GAIN_CONTROL
    adjust_csi_gain(&info->rx_ctrl);
#endif

    wifi_send_csi(sample);
}

#if CONFIG_GAIN_CONTROL
/* Optional gain control for CSI */
static void adjust_csi_gain(wifi_pkt_rx_ctrl_t *rx_ctrl)
{
    if (!rx_ctrl) {
        WIFI_LOGE("Empty metadata\n");
        return;
    }

    float compensate_gain = 1.0f;
    static uint32_t count = 0;
    static uint8_t agc_gain = 0;
    static int8_t fft_gain = 0;
    static uint8_t agc_gain_baseline = 0;
    static int8_t fft_gain_baseline = 0;

    esp_csi_gain_ctrl_get_rx_gain(*rx_ctrl, &agc_gain, &fft_gain);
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
    out->max_scan_ap_num = CONFIG_MAX_AP_NUMBER;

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


///////// TODO ZONE ////////////////
///
///

static void ftm_event_handler(void *arg, esp_event_base_t event_base,
                          int32_t event_id, void *event_data)
{
	if (event_id == WIFI_EVENT_FTM_REPORT) {
        wifi_event_ftm_report_t *event = (wifi_event_ftm_report_t *) event_data;

        s_rtt_est = event->rtt_est;
        s_dist_est = event->dist_est;
        s_ftm_report_num_entries = event->ftm_report_num_entries;
        if (event->status == FTM_STATUS_SUCCESS) {
            xEventGroupSetBits(s_ftm_event_group, FTM_REPORT_BIT);
        } else if (event->status == FTM_STATUS_USER_TERM) {
            /* Do Nothing */
            ESP_LOGI(TAG_STA, "User terminated FTM procedure");
        } else {
            ESP_LOGI(TAG_STA, "FTM procedure with Peer("MACSTR") failed! (Status - %d)",
                     MAC2STR(event->peer_mac), event->status);
            xEventGroupSetBits(s_ftm_event_group, FTM_FAILURE_BIT);
        }
    } else if (event_id == WIFI_EVENT_AP_START) {
        s_ap_started = true;
    } else if (event_id == WIFI_EVENT_AP_STOP) {
        s_ap_started = false;
    }
}

static void ftm_print_report(void)
{
    int i;
    char *log = NULL;
    wifi_ftm_report_entry_t *ftm_report = NULL;

    if (s_ftm_report_num_entries == 0) {
        /* FTM Failure case */
        return;
    }

    if (!g_report_lvl) {
        /* No need to print, just free the internal FTM report */
        esp_wifi_ftm_get_report(NULL, 0);
        goto exit;
    }

    ftm_report = malloc(sizeof(wifi_ftm_report_entry_t) * s_ftm_report_num_entries);
    if (!ftm_report) {
        ESP_LOGE(TAG_STA, "Failed to alloc buffer for FTM report");
        goto exit;
    }
    bzero(ftm_report, sizeof(wifi_ftm_report_entry_t) * s_ftm_report_num_entries);
    if (ESP_OK != esp_wifi_ftm_get_report(ftm_report, s_ftm_report_num_entries)) {
        ESP_LOGE(TAG_STA, "Could not get FTM report");
        goto exit;
    }

    log = malloc(200);
    if (!log) {
        ESP_LOGE(TAG_STA, "Failed to alloc buffer for FTM report");
        goto exit;
    }

    bzero(log, 200);
    sprintf(log, "%s%s%s%s", g_report_lvl & BIT0 ? " Diag |":"", g_report_lvl & BIT1 ? "   RTT   |":"",
                 g_report_lvl & BIT2 ? "       T1       |       T2       |       T3       |       T4       |":"",
                 g_report_lvl & BIT3 ? "  RSSI  |":"");
    ESP_LOGI(TAG_STA, "FTM Report:");
    ESP_LOGI(TAG_STA, "|%s", log);
    for (i = 0; i < s_ftm_report_num_entries; i++) {
        char *log_ptr = log;

        bzero(log, 200);
        if (g_report_lvl & BIT0) {
            log_ptr += sprintf(log_ptr, "%6d|", ftm_report[i].dlog_token);
        }
        if (g_report_lvl & BIT1) {
            if (ftm_report[i].rtt != UINT32_MAX)
                log_ptr += sprintf(log_ptr, "%7" PRIi32 "  |", ftm_report[i].rtt);
            else
                log_ptr += sprintf(log_ptr, " INVALID |");
        }
        if (g_report_lvl & BIT2) {
            log_ptr += sprintf(log_ptr, "%14llu  |%14llu  |%14llu  |%14llu  |", ftm_report[i].t1,
                                        ftm_report[i].t2, ftm_report[i].t3, ftm_report[i].t4);
        }
        if (g_report_lvl & BIT3) {
            log_ptr += sprintf(log_ptr, "%6d  |", ftm_report[i].rssi);
        }
        ESP_LOGI(TAG_STA, "|%s", log);
    }

exit:
    if (log) {
        free(log);
    }
    if (ftm_report) {
        free(ftm_report);
    }
    s_ftm_report_num_entries = 0;
}

esp_err_t wifi_add_mode(wifi_mode_t mode)
{
    wifi_mode_t cur_mode, new_mode = mode;

    if (esp_wifi_get_mode(&cur_mode)) {
        ESP_LOGE(TAG_STA, "Failed to get mode!");
        return ESP_FAIL;
    }

    if (mode == WIFI_MODE_STA) {
        if (cur_mode == WIFI_MODE_STA || cur_mode == WIFI_MODE_APSTA) {
            wifi_ap_record_t ap_info;
            esp_err_t ret = esp_wifi_sta_get_ap_info(&ap_info);
            if (ret == ESP_OK) {
                s_reconnect = false;
                ESP_ERROR_CHECK( esp_wifi_disconnect() );
            }
            return ESP_OK;
        } else if (cur_mode == WIFI_MODE_AP) {
            new_mode = WIFI_MODE_APSTA;
        } else {
            new_mode = WIFI_MODE_STA;
        }
    } else if (mode == WIFI_MODE_AP) {
        if (cur_mode == WIFI_MODE_AP || cur_mode == WIFI_MODE_APSTA) {
            /* Do nothing */
            return ESP_OK;
        } else if (cur_mode == WIFI_MODE_STA) {
            new_mode = WIFI_MODE_APSTA;
        } else {
            new_mode = WIFI_MODE_AP;
        }
    }

    ESP_ERROR_CHECK( esp_wifi_set_mode(new_mode) );
    return ESP_OK;
}

static bool wifi_cmd_ap_set(const char* ssid, const char* pass, uint8_t channel, uint8_t bw)
{
    s_reconnect = false;
    strlcpy((char*) g_ap_config.ap.ssid, ssid, MAX_SSID_LEN);
    if (pass) {
        if (strlen(pass) != 0 && strlen(pass) < 8) {
            s_reconnect = true;
            ESP_LOGE(TAG_AP, "password cannot be less than 8 characters long");
            return false;
        }
        strlcpy((char*) g_ap_config.ap.password, pass, MAX_PASSPHRASE_LEN);
    }
    if (!(channel >=1 && channel <= 14)) {
        ESP_LOGE(TAG_AP, "Channel cannot be %d!", channel);
        return false;
    }
    if (bw != 20 && bw != 40) {
        ESP_LOGE(TAG_AP, "Cannot set %d MHz bandwidth!", bw);
        return false;
    }

    if (ESP_OK != wifi_add_mode(WIFI_MODE_AP)) {
        return false;
    }
    wifi_bandwidths_t bws = {0};
    wifi_protocols_t proto = {0};

    bws.ghz_2g = WIFI_BW20;
    esp_wifi_set_bandwidths(WIFI_IF_AP, &bws);

    if (strlen(pass) == 0) {
        g_ap_config.ap.authmode = WIFI_AUTH_OPEN;
    }
    g_ap_config.ap.channel = channel;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &g_ap_config));
    ESP_LOGI(TAG_AP, "Starting SoftAP with FTM Responder support, SSID - %s, Password - %s, Primary Channel - %d, Bandwidth - %dMHz",
                        ap_args.ssid->sval[0], ap_args.password->sval[0], channel, bw);

    return true;
}

static int wifi_cmd_ap(int argc, char** argv)
{
    int nerrors = arg_parse(argc, argv, (void**) &ap_args);

    if (nerrors != 0) {
        arg_print_errors(stderr, ap_args.end, argv[0]);
        return 1;
    }

    if (!wifi_cmd_ap_set(ap_args.ssid->sval[0], ap_args.password->sval[0],
                                ap_args.channel->count != 0 ? ap_args.channel->ival[0] : DEFAULT_AP_CHANNEL,
                                ap_args.bandwidth->count != 0 ? ap_args.bandwidth->ival[0] : DEFAULT_AP_BANDWIDTH)) {
        ESP_LOGE(TAG_AP, "Failed to start SoftAP!");
        return 1;
    }

    return 0;
}

wifi_ap_record_t *find_ftm_responder_ap(const char *ssid)
{
    bool retry_scan = false;
    uint8_t i;

    if (!ssid)
        return NULL;

retry:
    if (!g_ap_list_buffer || (g_scan_ap_num == 0)) {
        ESP_LOGI(TAG_STA, "Scanning for %s", ssid);
        if (false == wifi_perform_scan(ssid, true)) {
            return NULL;
        }
    }

    for (i = 0; i < g_scan_ap_num; i++) {
        if (strcmp((const char *)g_ap_list_buffer[i].ssid, ssid) == 0)
            return &g_ap_list_buffer[i];
    }

    if (!retry_scan) {
        retry_scan = true;
        if (g_ap_list_buffer) {
            free(g_ap_list_buffer);
            g_ap_list_buffer = NULL;
        }
        goto retry;
    }

    ESP_LOGI(TAG_STA, "No matching AP found");

    return NULL;
}

static int wifi_cmd_ftm(int argc, char **argv)
{
    int nerrors = arg_parse(argc, argv, (void **) &ftm_args);
    wifi_ap_record_t *ap_record, ap_info;
    uint32_t wait_time_ms = DEFAULT_WAIT_TIME_MS;
    EventBits_t bits;

    wifi_ftm_initiator_cfg_t ftmi_cfg = {
        .frm_count = 32,
        .burst_period = 2,
    };

    if (nerrors != 0) {
        arg_print_errors(stderr, ftm_args.end, argv[0]);
        return 0;
    }

    if (ftm_args.initiator->count != 0 && ftm_args.responder->count != 0) {
        ESP_LOGE(TAG_STA, "Invalid FTM cmd argument");
        return 0;
    }

    if (ftm_args.responder->count != 0)
        goto ftm_responder;

    esp_err_t ret = esp_wifi_sta_get_ap_info(&ap_info);
    if (ret == ESP_OK && !ftm_args.ssid->count) {
        memcpy(ftmi_cfg.resp_mac, ap_info.bssid, ETH_ALEN);
        ftmi_cfg.channel = ap_info.primary;
    } else if (ftm_args.ssid->count == 1) {
        ap_record = find_ftm_responder_ap(ftm_args.ssid->sval[0]);
        if (ap_record) {
            memcpy(ftmi_cfg.resp_mac, ap_record->bssid, 6);
            ftmi_cfg.channel = ap_record->primary;
        } else {
            return 0;
        }
    } else {
        ESP_LOGE(TAG_STA, "Provide SSID of the AP in disconnected state!");
        return 0;
    }

    if (ftm_args.frm_count->count != 0) {
        uint8_t count = ftm_args.frm_count->ival[0];
        if (count != 0 && count != 8 && count != 16 &&
            count != 24 && count != 32 && count != 64) {
            ESP_LOGE(TAG_STA, "Invalid Frame Count! Valid options are 0/8/16/24/32/64");
            return 0;
        }
        ftmi_cfg.frm_count = count;
    }

    if (ftm_args.burst_period->count != 0) {
        if (ftm_args.burst_period->ival[0] >= 0 &&
                ftm_args.burst_period->ival[0] <= 100) {
            ftmi_cfg.burst_period = ftm_args.burst_period->ival[0];
        } else {
            ESP_LOGE(TAG_STA, "Invalid Burst Period! Valid range is 0-100");
            return 0;
        }
    }

    ESP_LOGI(TAG_STA, "Requesting FTM session with Frm Count - %d, Burst Period - %dmSec (0: No Preference)",
             ftmi_cfg.frm_count, ftmi_cfg.burst_period*100);

    if (ESP_OK != esp_wifi_ftm_initiate_session(&ftmi_cfg)) {
        ESP_LOGE(TAG_STA, "Failed to start FTM session");
        return 0;
    }

    if (ftmi_cfg.burst_period) {
        /* Wait at least double the duration of maximum FTM bursts */
        wait_time_ms = (ftmi_cfg.burst_period * 100) * (MAX_FTM_BURSTS * 2);
    }
    bits = xEventGroupWaitBits(s_ftm_event_group, FTM_REPORT_BIT | FTM_FAILURE_BIT,
                                           pdTRUE, pdFALSE, wait_time_ms / portTICK_PERIOD_MS);
    if (bits & FTM_REPORT_BIT) {
        /* Print detailed data from FTM session */
        ftm_print_report();
        ESP_LOGI(TAG_STA, "Estimated RTT - %" PRId32 " nSec, Estimated Distance - %" PRId32 ".%02" PRId32 " meters",
                          s_rtt_est, s_dist_est / 100, s_dist_est % 100);
    } else if (bits & FTM_FAILURE_BIT) {
        /* FTM Failure case */
        ESP_LOGE(TAG_STA, "FTM procedure failed!");
    } else {
        /* Timeout, end session gracefully */
        ESP_LOGE(TAG_STA, "FTM procedure timed out!");
        esp_wifi_ftm_end_session();
    }

    return 0;

ftm_responder:
    if (ftm_args.offset->count != 0) {
        int16_t offset_cm = ftm_args.offset->ival[0];

        esp_wifi_ftm_resp_set_offset(offset_cm);
    }

    if (ftm_args.enable->count != 0) {
        if (!s_ap_started) {
            ESP_LOGE(TAG_AP, "Start the SoftAP first with 'ap' command");
            return 0;
        }
        g_ap_config.ap.ftm_responder = true;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &g_ap_config));
        ESP_LOGI(TAG_AP, "Re-starting SoftAP with FTM Responder enabled");

        return 0;
    }

    if (ftm_args.disable->count != 0) {
        if (!s_ap_started) {
            ESP_LOGE(TAG_AP, "Start the SoftAP first with 'ap' command");
            return 0;
        }
        g_ap_config.ap.ftm_responder = false;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &g_ap_config));
        ESP_LOGI(TAG_AP, "Re-starting SoftAP with FTM Responder disabled");
    }

    return 0;
}
