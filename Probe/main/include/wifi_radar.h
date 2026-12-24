#ifndef WIFI_AP_SCANNER
#define WIFI_AP_SCANNER

#include "esp_wifi.h"

/* CSI data buffer maximum size.
 * According to IDF 6.0 documentation for esp32c3 (40MHz BW)
 * */
#define CONFIG_CSI_MAX_LEN  612
#define WIFI_SSID_MAX_LEN   32

/* Without 0x30 ID byte and length byte */
#define WIFI_RSN_MAX_LEN    255

/* Maximum amount of APs to detect during a scan */
#define CONFIG_MAX_AP_NUMBER 20

typedef enum {
    WIFI_SNAPSHOT_REQUEST,
    WIFI_FTM_INITIATOR_REQUEST,
    WIFI_FTM_RESPONDER_REQUEST
} wifi_op_t;

typedef enum {
    WIFI_MGMT_BEACON = 0,
    WIFI_MGMT_DEAUTH,
    WIFI_MGMT_DISASSOC,
    WIFI_MGMT_PROBE_REQ,
    WIFI_MGMT_PROBE_RESP,
    WIFI_MGMT_AUTH,
    WIFI_MGMT_ASSOC_REQ,
    WIFI_MGMT_ASSOC_RESP,
    WIFI_MGMT_REASSOC_REQ,
    WIFI_MGMT_REASSOC_RESP,
    WIFI_MGMT_ACTION,
    WIFI_MGMT_OTHER
} wifi_mgmt_type_t;

/* Wi-Fi snapshots */
typedef struct {
    uint16_t dwell_time_ms;
    uint8_t channel;
    bool active_scan;
} wifi_snapshot_config_t;

typedef struct {
    int64_t timestamp_us;
    uint16_t count; 
    wifi_ap_record_t records[CONFIG_MAX_AP_NUMBER];
} wifi_snapshot_t;

/* Wi-Fi CSI */
typedef struct {
    float compensation_gain;
    uint8_t agc_gain;
    int8_t fft_gain;
} csi_gain_t;

typedef struct {
    int64_t timestamp_us;
    wifi_pkt_rx_ctrl_t metadata;
    uint8_t mac[6];
    csi_gain_t gain;
    uint16_t len;
    uint8_t data[CONFIG_CSI_MAX_LEN];
} wifi_csi_measurement_t;

/* Wi-Fi mgmt */
typedef struct {
    int64_t timestamp_us;

    wifi_mgmt_type_t type;

    uint8_t receiver[6];
    uint8_t transmitter[6];
    uint8_t bssid[6];

    uint16_t frame_control;
    uint16_t sequence_number;
    uint16_t reason_code;
    uint16_t beacon_interval;

    uint8_t ssid_len;
    uint8_t ssid[WIFI_SSID_MAX_LEN];

    uint8_t rsn_len;
    uint8_t rsn[WIFI_RSN_MAX_LEN];

    wifi_pkt_rx_ctrl_t metadata;

} wifi_mgmt_measurement_t;

/* Wi-Fi FTM */
typedef struct {
    uint8_t peer_mac[6];
    uint8_t channel;
    uint8_t burst_period;
    uint8_t num_frames_per_burst;
} wifi_ftm_config_t;

/* Wi-Fi application request */
typedef struct {
    wifi_op_t type;
    union {
        wifi_snapshot_config_t snapshot;
        wifi_ftm_config_t ftm;
    } config;
} wifi_req_t;


esp_err_t wifi_server_init(void);
void wifi_server_run(void *arg);
esp_err_t wifi_server_send_request(wifi_req_t *req);
esp_err_t wifi_server_free_csi_sample(wifi_csi_measurement_t *sample);
esp_err_t wifi_server_free_snapshot(wifi_snapshot_t *sample);
esp_err_t wifi_server_free_csi_queue(void);
esp_err_t wifi_server_free_snapshot_queue(void);
esp_err_t wifi_server_free_mgmt_sample(wifi_mgmt_measurement_t *sample);
esp_err_t wifi_server_free_mgmt_queue(void);

#endif // !WIFI_AP_SCANNER
