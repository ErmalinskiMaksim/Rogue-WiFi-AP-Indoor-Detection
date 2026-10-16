#include "common.h"
#include "application_layer.h"
#include "wifi_radar.h"

/* Synchronization settings */
#define APPLICATION_SYNC_PERIOD_US      60000000 
#define APPLICATION_SNAPSHOT_PERIOD_US  60000000

/* External message codes */
#define APPLICATION_MESSAGE_AUTH 0x01
#define APPLICATION_MESSAGE_SYNC 0x02
#define APPLICATION_MESSAGE_MEAS 0x03
#define APPLICATION_MESSAGE_MEAS_SNAPSHOT   0x01
#define APPLICATION_MESSAGE_MEAS_CSI        0x02

typedef enum {
    APPLICATION_INACTIVE_STATUS,
    APPLICATION_AUTH_STATUS,
    APPLICATION_ACTIVE_STATUS
} application_status_t;

typedef enum {
    APPLICATION_SYNC_SCHEDULED,
    APPLICATION_SYNC_REQUEST_SENT,
    APPLICATION_SYNC_RESPONSE_RECEIVED
} application_sync_state_t;

typedef struct {
    int64_t next_us;
    int64_t sent_us;
    int64_t received_us;
    application_sync_state_t state;
} application_sync_t;

typedef struct {
    application_sync_state_t sync;
    int64_t next_snapshot_us;
    uint32_t session_id;
    wifi_csi_measurement_t *pending_csi;
    wifi_snapshot_t *pending_snapshot;
    application_status_t status;
} application_state_t;

/* Sync */
static void request_sync(void);
static void application_schedule_sync(void);

/* Authentication */
static void process_auth_rx(raw_network_data_t *packet);

/* CSI */
static void discard_queued_csi(void);
static esp_err_t process_csi_sample(raw_network_data_t *packet);
static void release_csi(wifi_csi_measurement_t *sample);
static esp_err_t application_encode_csi(wifi_csi_measurement_t *sample, uint8_t *data, int datasize, int *len);

/* Snapshots */
static void discard_queued_snapshots(void);
static esp_err_t process_wifi_snapshot(raw_network_data_t *packet);
static void release_snapshot(wifi_snapshot_t *snapshot);
static esp_err_t application_encode_snapshot(wifi_snapshot_t *snapshot, uint8_t *data, int datasize, int *len)
static void application_request_snapshot(void);


/* Radar queues */
extern QueueHandle_t wifi_req_queue;
extern QueueHandle_t wifi_snapshot_queue;
extern QueueHandle_t wifi_csi_queue;

/* Connection coordinator queues */
extern QueueHandle_t conn_evt_queue;

/* Application session state */
application_state_t application_session;

esp_err_t application_init(void)
{
    if (application_session.status == APPLICATION_ACTIVE_STATUS)
        return ESP_OK;

    int64_t now_us = esp_timer_get_time();

    application_session = {
        .sync = {
            .next_us = now_us + APPLICATION_SYNC_PERIOD_US,
        },
        .next_snapshot_us = now_us + APPLICATION_SNAPSHOT_PERIOD_US,
        .session_id = 0,
        .pending_csi = NULL,
        .pending_snapshot = NULL,
        .status = APPLICATION_AUTH_STATUS,
    };

    discard_queued_csi();
    discard_queued_snapshots();

    return ESP_OK;
}

void application_deinit(void) 
{
    release_csi(application_session.pending_csi);
    release_snapshot(application_session.pending_snapshot);

    memset(&application_session, 0, sizeof(application_session));
    application_session.status = APPLICATION_INACTIVE_STATUS;
}

/* Called by conn_coordinate() on every iteration.
 * allow_measurements is true only when the application
 * session is authenticated and ready.
 */
void application_poll(void)
{
    if (application_session.status == APPLICATION_INACTIVE_STATUS) {
        return;
    }

    int64_t now_us = esp_timer_get_time();

    /* 1. Consume CSI without blocking.
     * Keep the newest sample and release older ones.
     */
    wifi_csi_measurement_t *sample = NULL;

    // TODO maybe ignore while not authenticated
    while (xQueueReceive(wifi_csi_queue, &sample, 0) == pdTRUE) {
        if (sample == NULL) {
            continue;
        }

        if (application_session.status == APPLICATION_AUTH_STATUS) {
            wifi_server_free_csi_sample(sample);
            continue;
        }

        if (application_session.pending_csi) {
            wifi_server_free_csi_sample(
                    application_session.pending_csi);
        }

        application_session.pending_csi = sample;
    }

    /* Don't schedule session traffic before AUTH succeeds. */
    if (application_session.status == APPLICATION_AUTH_STATUS) {
        return;
    }

    /* 2. Schedule periodic SYNC. */
    if (now_us >= application_session.sync.next_us) {
        application_schedule_sync();
        application_session.sync.next_us = now_us +
            (int64_t)APP_SYNC_PERIOD_US;
    }

    /* 3. Schedule periodic Wi-Fi snapshot. */
    if (now_us >= application_session.next_snapshot_us) {
        application_request_snapshot();
        application_session.next_snapshot_us = now_us +
            (int64_t)APP_SNAPSHOT_PERIOD_US;
    }
}

esp_err_t application_process_rx_packets(raw_network_data_t *packet)
{
    switch (application_session.status) {
        case APPLICATION_AUTH_STATUS:
            process_auth_rx(packet);
            break;
        case APPLICATION_ACTIVE_STATUS:
            // TODO: sync packets
            break;
        default: 
            return ESP_FAIL;
    }

    return ESP_OK;
}

/* Prepares exactly one packet at a time for sending */
esp_err_t application_process_tx_packets(raw_network_data_t *packet)
{
    if (!packet) {
        return ESP_ERR_INVALID_ARG;
    }

    packet->len = 0;

    /* Control has highest priority */
    if (application_control_tx_ready()) {
        return application_encode_next_control(packet);
    }
    /* Snapshots have high priority */
    if (application_session.pending_snapshot) {
        return process_wifi_snapshot(packet);
    }
    /* CSI has the lowest priority */
    if (application_session.pending_csi) {
        return process_csi_sample(packet);
    }

    /* Nothing was ready to be sent */
    return ESP_FAIL;
}

static void discard_queued_csi(void)
{
    wifi_csi_measurement_t *sample = NULL;

    while (xQueueReceive(wifi_csi_queue, &sample, 0) == pdTRUE) {
        if (sample) {
            esp_err_t err = wifi_server_free_csi_sample(sample);

            if (err != ESP_OK) {
                // TODO 
            }
        }
    }
}

static void discard_queued_snapshots(void)
{
    wifi_snapshot_t *snapshot = NULL;

    while (xQueueReceive(wifi_snapshot_queue, &snapshot, 0) == pdTRUE) {
        if (snapshot) {
            esp_err_t err = wifi_server_free_snapshot(snapshot);

            if (err != ESP_OK) {
                // TODO
            }
        }
    }
}

static void application_schedule_sync(void)
{
    application_session.sync.state = APPLICATION_SYNC_SCHEDULED; 
}

/* Processes AUTH incoming data: [cmd_type:1][session_id:4] */
static void process_auth_rx(raw_network_data_t *packet) 
{
    // TODO improve
    if (!packet || packet->len != 5 
            || packet->data[0] != APPLICATION_MESSAGE_AUTH) {
        conn_send_evt(CONN_EVT_APPLICATION_SESSION_AUTH_FAILED);
        return;
    }
    
    memcpy(&application_session.session_id, packet->data[1],
            packet->len);
}

/* Main CSI data processing procedure */
static esp_err_t process_csi_sample(raw_network_data_t *packet)
{
    if (!application_session.pending_csi) {
        return ESP_ERR_NOT_FOUND;
    }

    /* Encode directly into the connection manager's
     * packet buffer. No second large TX frame.
     */
    esp_err_t err = application_encode_csi(
        application_session.pending_csi,
        packet->data,
        sizeof(packet->data),
        &packet->len
    );

    /* The serializer must have finished copying every
     * field before this buffer is returned to the pool.
     */
    release_csi(application_session.pending_csi);

    return err;
}

/* Releases CSI data back to the radar */
static void release_csi(wifi_csi_measurement_t *sample)
{
    if (!sample)
        return;

    if (wifi_server_free_csi_sample(sample) != ESP_OK) { 
        // TODO 
    }
}

/* Encodes the CSI sample into a binary network packet */
static esp_err_t application_encode_csi(wifi_csi_measurement_t *sample, uint8_t *data, int datasize, int *len)
{
    /* Packet format (size = 41-653 bytes)
     * [[cmd_type:1][cmd_op:1][session_id:4]] - header
     * [time:8][id:8][mac:6][compensation_gain:4(float)]
     * [rssi:1][rate(5)+sig_mode(2)+cwb(1):1][mcs(7)+smoothing(1):1]
     * [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1]
     * [noise_floor:1][ampdu_cnt:1][channel(4)+secondary_channel(4):1]
     * [len:2][data:0-612]
     * */

    if (!sample || datasize < 41 + sample->len)
        return ESP_FAIL;
    
    uint16_t offset = 0;
    /* [cmd_type:1] */
    data[offset++] = APPLICATION_MESSAGE_MEAS;
    /* [meas_type:1] */
    data[offset++] = APPLICATION_MESSAGE_MEAS_CSI;
    /* [session_id:4] */
    memcpy(&data[offset], &application_session.session_id, sizeof(application_session.session_id));
    offset += sizeof(application_session.session_id);
    /* [time:8] */
    memcpy(&data[offset], &sample->timestamp_us, sizeof(sample->timestamp_us));
    offset += sizeof(sample->timestamp_us);
    /* [id:8] */
    memcpy(&data[offset], &sample->id, sizeof(sample->id));
    offset += sizeof(sample->id);
    /* [mac:6] */
    memcpy(&data[offset], &sample->mac, sizeof(sample->mac));
    offset += sizeof(sample->mac);
    /* [compensation_gain:4(float)] */
    memcpy(&data[offset], &sample->compensate_gain, 
            sizeof(sample->compensate_gain));
    offset += sizeof(sample->compensate_gain);
    /* [rssi:1] */
    data[offset++] = sample->metadata.rssi;
    /* [rate(5)+sig_mode(2)+cwb(1):1] */
    data[offset++] = (sample->metadata.rate << 3) 
        + (sample->metadata.sig_mode << 1) + sample->metadata.cwb;
    /* [mcs(7)+smoothing(1):1] */
    data[offset++] = 
        (sample->metadata.mcs << 1) + sample->metadata.smoothing;
    /* [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1] */
    data[offset++] = (sample->metadata.not_sounding << 5)
        + (sample->metadata.aggregation << 3)
        + (sample->metadata.stbc << 2)
        + (sample->metadata.fec_coding << 1)
        + sample->metadata.sgi;
    /* [noise_floor:1] */
    data[offset++] = sample->metadata.noise_floor;
    /* [ampdu_cnt:1] */
    data[offset++] = sample->metadata.ampdu_cnt;
    /* [channel(4)+secondary_channel(4):1] */
    data[offset++] = (sample->metadata.channel << 4)
        + sample->metadata.secondary_channel;
    /* [len:2] */
    memcpy(&data[offset], &sample->len, sizeof(sample->len));
    offset += sizeof(sample->len);
    /* [data:0-612] */
    memcpy(data[offset], &sample->data, sample->len);
    offset += sample->len;

    *len = offset;

    return ESP_OK;
}

/* Main WiFi snapshot processing procedure */
static esp_err_t process_wifi_snapshot(raw_network_data_t *packet)
{
    if (!application_session.pending_snapshot) {
        return ESP_ERR_NOT_FOUND;
    }

    /* Encode directly into the connection manager's
     * packet buffer. No second large TX frame.
     */
    esp_err_t err = application_encode_snapshot(
        application_session.pending_snapshot,
        packet->data,
        sizeof(packet->data),
        &packet->len
    );

    /* The serializer must have finished copying every
     * field before this buffer is returned to the pool.
     */
    release_snapshot(snapshot);

    return err;
}

static esp_err_t application_encode_snapshot(wifi_snapshot_t *snapshot, uint8_t *data, int datasize, int *len)
{
    if (!snapshot || datasize < snapshot->len)
        return ESP_FAIL;

    /* [[cmd_type:1][cmd_op:1][session_id:4]] <- header
     * [time:8][id:8][coun]
     * */

typedef struct {
    int64_t timestamp_us;
    uint64_t id;
    uint16_t count; 
    wifi_ap_record_t records[CONFIG_MAX_AP_NUMBER];
} wifi_snapshot_t;
}

/* Releases snapshot back to the radar */
static void release_snapshot(wifi_snapshot_t *snapshot)
{
    if (!snapshot)
        return;

    if (wifi_server_free_snapshot(snapshot) != ESP_OK) {
        // TODO
    }
}

/* Requests a WiFi snapshot from the radar */
static void application_request_snapshot(void)
{
    wifi_req_t req = {
        .type = WIFI_SNAPSHOT_REQUEST,
        .config.snapshot = {
            .dwell_time_ms = 80,
            .channel = 0,
            .active_scan = true,
        },
    }

    /* If scheduling fails, skip */
    xQueueSend(wifi_req_queue, &req, 0);
}
