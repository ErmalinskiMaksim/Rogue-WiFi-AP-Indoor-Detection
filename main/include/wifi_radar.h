#ifndef WIFI_AP_SCANNER
#define WIFI_AP_SCANNER

typedef struct {
    struct arg_str *ssid;
    struct arg_str *password;
    struct arg_int *channel;
    struct arg_int *bandwidth;
    struct arg_end *end;
} wifi_ap_args_t;

typedef struct {
    /* FTM Initiator */
    struct arg_lit *initiator;
    struct arg_int *frm_count;
    struct arg_int *burst_period;
    struct arg_str *ssid;
    /* FTM Responder */
    struct arg_lit *responder;
    struct arg_lit *enable;
    struct arg_lit *disable;
    struct arg_int *offset;
    struct arg_end *end;
} wifi_ftm_args_t;


/* CSI data buffer maximum size.
 * According to IDF 6.0 documentation for esp32c3 (40MHz BW)
 * */
#define CONFIG_CSI_MAX_LEN 612

/* Maximum amount of APs to detect during a scan */
#define CONFIG_MAX_AP_NUMBER 20

typedef enum {
    WIFI_SNAPSHOT_REQUEST,
    WIFI_FTM_INITIATOR_REQUEST,
    WIFI_FTM_RESPONDER_REQUEST
} wifi_op_t;

typedef struct {
    uint16_t dwell_time_ms;
    uint8_t channel;
    bool active_scan;
} wifi_snapshot_config_t;

typedef struct {
    int64_t timestamp_us;
    uint64_t id;
    uint16_t count; 
    wifi_ap_record_t records[CONFIG_MAX_AP_NUMBER];
} wifi_snapshot_t;

typedef struct {
    int64_t timestamp_us;
    uint64_t id;
    wifi_pkt_rx_ctrl_t metadata;
    uint8_t peer_mac[6];
    float compensation_gain;
    uint16_t len;
    uint8_t data[CONFIG_CSI_MAX_LEN];
} wifi_csi_measurement_t;

typedef struct {
    uint8_t peer_mac[6];
    uint8_t channel;
    uint8_t burst_period;
    uint8_t num_frames_per_burst;
} wifi_ftm_config_t;

typedef struct {
    wifi_op_t type;
    union {
        wifi_snapshot_config_t snapshot;
        wifi_ftm_config_t ftm;
    } config;
} wifi_req_t;


void wifi_server_init(void);
void wifi_server_run(void *arg);
esp_err_t wifi_server_free_csi_sample(wifi_csi_measurement_t *sample);
esp_err_t wifi_server_free_snapshot(wifi_snapshot_t *sample);

#endif // !WIFI_AP_SCANNER
