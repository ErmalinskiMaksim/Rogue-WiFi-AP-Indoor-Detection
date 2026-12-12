#include "common.h"
#include "application_layer.h"
#include "conn_coordinator.h"
#include "wifi_radar.h"
#include "esp_timer.h"

/* Synchronization settings */
#define APPLICATION_SYNC_PERIOD_US          40000000 
#define APPLICATION_SNAPSHOT_PERIOD_US      30000000
#define APPLICATION_MAX_AUTH_WAIT_TIME_US   5000000
#define APPLICATION_MAX_SYNC_WAIT_TIME_US   5000000

/* External message codes */
#define APPLICATION_MESSAGE_AUTH 0x01
#define APPLICATION_MESSAGE_SYNC 0x02
#define APPLICATION_MESSAGE_MEAS 0x03
#define APPLICATION_MESSAGE_MEAS_SNAPSHOT   0x01
#define APPLICATION_MESSAGE_MEAS_CSI        0x02
#define APPLICATION_MESSAGE_MEAS_MGMT       0x03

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
    int64_t rtt;
    application_sync_state_t state;
} application_sync_t;

typedef struct {
    application_sync_t sync;
    int64_t next_snapshot_us;
    int64_t auth_req_time_us;
    uint32_t session_id;
    wifi_csi_measurement_t *pending_csi;
    wifi_snapshot_t *pending_snapshot;
    wifi_mgmt_measurement_t *pending_mgmt;
    application_status_t status;
    bool initialised;
} application_state_t;

/* Helpers */
static void encode_frame_length(uint8_t *dst, uint32_t len);

/* Sync */
static esp_err_t request_sync(raw_network_data_t *packet);
static void application_schedule_sync(void);
static void process_sync_rx(raw_network_data_t *packet);
static esp_err_t application_encode_sync(int64_t time, uint8_t *data, int datasize, int *len);
static esp_err_t application_decode_sync(raw_network_data_t *packet, int64_t *time);
static void process_sync_timeout(int64_t now_us);

/* Authentication */
static esp_err_t request_auth(raw_network_data_t *packet);
static void process_auth_rx(raw_network_data_t *packet);
static esp_err_t application_encode_auth(uint8_t *data, int datasize, int *len);
static esp_err_t application_decode_auth(raw_network_data_t *packet);
static void process_auth_timeout(int64_t now_us);

/* CSI */
static void update_csi(void);
static esp_err_t process_csi_sample(raw_network_data_t *packet);
static void release_csi(wifi_csi_measurement_t *sample);
static esp_err_t application_encode_csi(wifi_csi_measurement_t *sample, uint8_t *data, int datasize, int *len);

/* Snapshots */
static void update_wifi_snapshots(void);
static esp_err_t process_wifi_snapshot(raw_network_data_t *packet);
static void release_snapshot(wifi_snapshot_t *snapshot);
static esp_err_t application_encode_snapshot(wifi_snapshot_t *snapshot, uint8_t *data, int datasize, int *len);
static void application_request_snapshot(void);

/* MGMT */
static void update_mgmt(void);
static esp_err_t process_mgmt_sample(raw_network_data_t *packet);
static void release_mgmt(wifi_mgmt_measurement_t *sample);
static esp_err_t application_encode_mgmt(wifi_mgmt_measurement_t *sample, uint8_t *data, int datasize, int *len);

/* Radar queues */
extern QueueHandle_t wifi_snapshot_queue;
extern QueueHandle_t wifi_csi_queue;
extern QueueHandle_t wifi_mgmt_queue;

/* Application session state */
application_state_t application_session;

esp_err_t application_init(void)
{
    if (application_session.status == APPLICATION_ACTIVE_STATUS)
        return ESP_OK;
    
    memset(&application_session.sync, 0,
        sizeof(application_session.sync));
    application_session.auth_req_time_us = -1;
    application_session.session_id = 0;
    application_session.pending_csi = NULL;
    application_session.pending_snapshot = NULL;
    application_session.pending_mgmt = NULL;

    esp_err_t err =  wifi_server_free_csi_queue();
    if (err != ESP_OK)
        return err;

    err = wifi_server_free_snapshot_queue();
    if (err != ESP_OK)
        return err;

    err = wifi_server_free_mgmt_queue();
    if (err == ESP_OK) {
        application_session.status = APPLICATION_AUTH_STATUS;
    }

    return err;
}

void application_deinit(void) 
{
    release_csi(application_session.pending_csi);
    release_snapshot(application_session.pending_snapshot);
    release_mgmt(application_session.pending_mgmt);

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

    /* Consume CSI and WiFi snapshots without blocking.
     * Keep the newest sample and release older ones
     */
    update_csi();
    update_wifi_snapshots();
    update_mgmt();

    /* Don't schedule session traffic before AUTH succeeds. */
    if (application_session.status == APPLICATION_AUTH_STATUS) {
        process_auth_timeout(now_us);
        return;
    }

    /* 2. Schedule periodic SYNC. */
    process_sync_timeout(now_us);
    if (now_us >= application_session.sync.next_us) {
        application_schedule_sync();
        application_session.sync.next_us = now_us +
            (int64_t)APPLICATION_SYNC_PERIOD_US;
    }

    /* 3. Schedule periodic Wi-Fi snapshot. */
    if (now_us >= application_session.next_snapshot_us) {
        application_request_snapshot();
        application_session.next_snapshot_us = now_us +
            (int64_t)APPLICATION_SNAPSHOT_PERIOD_US;
    }
}

esp_err_t application_process_rx_packets(raw_network_data_t *packet)
{
    if (packet == NULL || packet->len < 1) {
        return ESP_ERR_INVALID_ARG;
    }

    switch (application_session.status) {
    case APPLICATION_AUTH_STATUS:
        if (packet->data[0] != APPLICATION_MESSAGE_AUTH) {
            return ESP_FAIL;
        }

        process_auth_rx(packet);
        break;

    case APPLICATION_ACTIVE_STATUS:
        if (packet->len < 2) {
            return ESP_FAIL;
        }

        switch (packet->data[0]) {
        case APPLICATION_MESSAGE_SYNC:
            process_sync_rx(packet);
            break;

        default:
            return ESP_FAIL;
        }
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

    if (application_session.status == APPLICATION_AUTH_STATUS) {
        return request_auth(packet);
    }

    if (application_session.sync.state == APPLICATION_SYNC_SCHEDULED) {
        return request_sync(packet);
    }
    /* Snapshots have high priority */
    if (application_session.pending_snapshot) {
        return process_wifi_snapshot(packet);
    }
    /* Lowest priority */
    if (application_session.pending_csi) {
        return process_csi_sample(packet);
    }
    if (application_session.pending_mgmt) {
        return process_mgmt_sample(packet);
    }

    /* Nothing was ready to be sent */
    return ESP_FAIL;
}

/* Encodes the packet lenght as a byte array */
static void encode_frame_length(uint8_t *dst, uint32_t len)
{
    dst[0] = (uint8_t)(len >> 24);
    dst[1] = (uint8_t)(len >> 16);
    dst[2] = (uint8_t)(len >> 8);
    dst[3] = (uint8_t)len;
}

/* Decodes a byte array into the packet length */
uint32_t decode_frame_length(const uint8_t *src)
{
    return ((uint32_t)src[0] << 24) |
           ((uint32_t)src[1] << 16) |
           ((uint32_t)src[2] << 8) |
           (uint32_t)src[3];
}

/* Send a SYNC request to the station */
static esp_err_t request_sync(raw_network_data_t *packet)
{
    int64_t now_us = esp_timer_get_time();
    esp_err_t err = application_encode_sync(
        now_us,
        packet->data,
        sizeof(packet->data),
        &packet->len
    );
    
    if (err == ESP_OK) {
        application_session.sync.sent_us = now_us;
        application_session.sync.state = 
            APPLICATION_SYNC_REQUEST_SENT;
    }

    return err;
}

static void update_csi(void)
{
    wifi_csi_measurement_t *sample = NULL;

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
}

static void process_sync_rx(raw_network_data_t *packet)
{
    if (application_session.sync.state !=
            APPLICATION_SYNC_REQUEST_SENT) {
        return;
    }

    int64_t dt;
    esp_err_t err = application_decode_sync(packet, &dt);

    if (err != ESP_OK) {
        // TODO reset sync state 
        return;
    }

    application_session.sync.state = 
        APPLICATION_SYNC_RESPONSE_RECEIVED;
    application_session.sync.received_us = esp_timer_get_time();
    application_session.sync.rtt = 
        (application_session.sync.received_us - 
         application_session.sync.sent_us - dt) / 2;
}

static void application_schedule_sync(void)
{
    application_session.sync.state = APPLICATION_SYNC_SCHEDULED; 
}

static esp_err_t application_encode_sync(int64_t time, uint8_t *data, int datasize, int *len)
{
    /* [length_payload:4]
     * [[cmd_type:1][cmd_op:1][session_id:4]]
     * [time:8]
     * Total size: 14 bytes + 4 header
     * */ 

    const int required_size = 14;

    if (data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (datasize < required_size + APP_FRAME_HEADER_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    encode_frame_length(data, required_size);

    uint16_t offset = APP_FRAME_HEADER_SIZE;

    data[offset++] = APPLICATION_MESSAGE_SYNC;
    data[offset++] = 0;

    memcpy(&data[offset], &application_session.session_id,
           sizeof(application_session.session_id));
    offset += sizeof(application_session.session_id);

    memcpy(&data[offset], &time, sizeof(time));
    offset += sizeof(time);

    *len = offset;
    return ESP_OK;
}

static esp_err_t application_decode_sync(raw_network_data_t *packet, int64_t *time)
{
    /* [[cmd_type:1][cmd_op:1][session_id:4]] <- header 
     * [delta_time:8]
     * Total size: 14 bytes
     * */

    if (!packet || packet->len != 14) {
        return ESP_FAIL;
    }

    if (packet->data[0] != APPLICATION_MESSAGE_SYNC
        || memcmp(&packet->data[2], &application_session.session_id, 
            sizeof(application_session.session_id))) {
        return ESP_FAIL;
    }

    memcpy(time, &packet->data[
        2+sizeof(application_session.session_id)], 8);
    
    return ESP_OK;
}


static void process_sync_timeout(int64_t now_us)
{
    if (application_session.sync.state != 
            APPLICATION_SYNC_REQUEST_SENT) {
        return;
    }

    if (now_us >= APPLICATION_MAX_SYNC_WAIT_TIME_US
            + application_session.sync.sent_us) {
        application_session.sync.state = APPLICATION_SYNC_SCHEDULED;
        application_session.sync.next_us = now_us;
    }
}

static esp_err_t request_auth(raw_network_data_t *packet)
{
    esp_err_t err = application_encode_auth(
        packet->data,
        sizeof(packet->data),
        &packet->len
    );

    if (err == ESP_OK) {
        application_session.auth_req_time_us = esp_timer_get_time();
    }

    return err;
}

/* Processes AUTH incoming data: [cmd_type:1][session_id:4] */
static void process_auth_rx(raw_network_data_t *packet) 
{
    // TODO improve
    if (application_decode_auth(packet) != ESP_OK) {
        conn_send_evt(CONN_EVT_APPLICATION_SESSION_AUTH_FAILED);
        return;
    }

    application_session.status = APPLICATION_ACTIVE_STATUS;

    int64_t now_us = esp_timer_get_time();
    application_session.sync.next_us =
        now_us + APPLICATION_SYNC_PERIOD_US;
    application_session.next_snapshot_us =
        now_us + APPLICATION_SNAPSHOT_PERIOD_US;

    if (conn_send_evt(
            CONN_EVT_APPLICATION_SESSION_CONNECTED) != ESP_OK) {
        application_session.status = APPLICATION_AUTH_STATUS;
        application_session.session_id = 0;
        (void)conn_send_evt(
            CONN_EVT_APPLICATION_SESSION_AUTH_FAILED);
    }
}

static esp_err_t application_encode_auth(
    uint8_t *data,
    int datasize,
    int *len)
{
    enum {
        AUTH_PAYLOAD_SIZE = 7
    };

    if (data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (datasize < AUTH_PAYLOAD_SIZE + APP_FRAME_HEADER_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t mac[6];

    esp_err_t err = esp_wifi_get_mac(WIFI_IF_STA, mac);
    if (err != ESP_OK) {
        return err;
    }

    encode_frame_length(data, AUTH_PAYLOAD_SIZE);

    uint16_t offset = APP_FRAME_HEADER_SIZE;

    data[offset++] = APPLICATION_MESSAGE_AUTH;

    memcpy(&data[offset], mac, sizeof(mac));
    offset += sizeof(mac);

    *len = offset;

    return ESP_OK;
}

static esp_err_t application_decode_auth(raw_network_data_t *packet)
{
    if (!packet || packet->len != 5 
            || packet->data[0] != APPLICATION_MESSAGE_AUTH) {
        return ESP_FAIL;
    }
    
    memcpy(&application_session.session_id, &packet->data[1],
            sizeof(application_session.session_id));

    return ESP_OK;
}

static void process_auth_timeout(int64_t now_us)
{
    if (application_session.status != APPLICATION_AUTH_STATUS
            || application_session.auth_req_time_us < 0)
        return;

    if (now_us >= APPLICATION_MAX_AUTH_WAIT_TIME_US
            + application_session.auth_req_time_us) {
        if (conn_send_evt(CONN_EVT_APPLICATION_SESSION_AUTH_FAILED)
                == ESP_OK) {
            application_session.status = APPLICATION_INACTIVE_STATUS;
        }
    }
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
    application_session.pending_csi = NULL;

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
    /* Packet format (size = 41-653 bytes + 4 byte header)
     * [payload_length:4]
     * [[cmd_type:1][cmd_op:1][session_id:4]]
     * [time:8][id:8][mac:6][compensation_gain:4(float)]
     * [rssi:1][rate(5)+sig_mode(2)+cwb(1):1][mcs(7)+smoothing(1):1]
     * [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1]
     * [noise_floor:1][ampdu_cnt:1][channel(4)+secondary_channel(4):1]
     * [len:2][data:0-612]
     * */

    #define CSI_FIXED_SIZE 41
    #define CSI_MAX_DATA_SIZE 612
    #define CSI_MAX_PACKET_SIZE \
        (CSI_FIXED_SIZE + CSI_MAX_DATA_SIZE)

    if (sample == NULL || data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (sample->len > CSI_MAX_DATA_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    if (datasize < CSI_FIXED_SIZE + APP_FRAME_HEADER_SIZE
            + sample->len) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t offset = APP_FRAME_HEADER_SIZE;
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
    memcpy(&data[offset], &sample->compensation_gain, 
            sizeof(sample->compensation_gain));
    offset += sizeof(sample->compensation_gain);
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
    memcpy(&data[offset], &sample->data, sample->len);
    offset += sample->len;

    *len = offset;
    encode_frame_length(data, *len - APP_FRAME_HEADER_SIZE);

    return ESP_OK;
}

static void update_wifi_snapshots(void)
{
    wifi_snapshot_t *snapshot= NULL;

    while (xQueueReceive(wifi_snapshot_queue, &snapshot, 0) == pdTRUE) {
        if (snapshot== NULL) {
            continue;
        }

        if (application_session.status == APPLICATION_AUTH_STATUS) {
            wifi_server_free_snapshot(snapshot);
            continue;
        }

        if (application_session.pending_snapshot) {
            wifi_server_free_snapshot(
                    application_session.pending_snapshot);
        }

        application_session.pending_snapshot = snapshot;
    }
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
    release_snapshot(application_session.pending_snapshot);
    application_session.pending_snapshot = NULL;

    return err;
}

static esp_err_t application_encode_snapshot(wifi_snapshot_t *snapshot, uint8_t *data, int datasize, int *len)
{
    enum {
        SNAPSHOT_HEADER_SIZE = 24,
        AP_FIXED_SIZE = 11,
        MAX_AP_WIRE_SIZE = AP_FIXED_SIZE + MAX_SSID_LEN
    };

    if (snapshot == NULL || data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (snapshot->count > CONFIG_MAX_AP_NUMBER 
        || datasize < SNAPSHOT_HEADER_SIZE
        || datasize < SNAPSHOT_HEADER_SIZE + APP_FRAME_HEADER_SIZE
            + snapshot->count * MAX_AP_WIRE_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t offset = APP_FRAME_HEADER_SIZE;

    data[offset++] = APPLICATION_MESSAGE_MEAS;
    data[offset++] = APPLICATION_MESSAGE_MEAS_SNAPSHOT;

    memcpy(&data[offset], &application_session.session_id, 4);
    offset += 4;

    memcpy(&data[offset], &snapshot->timestamp_us, 8);
    offset += 8;

    memcpy(&data[offset], &snapshot->id, 8);
    offset += 8;

    uint16_t count = snapshot->count;
    memcpy(&data[offset], &count, 2);
    offset += 2;

    for (uint16_t i = 0; i < count; ++i) {
        const wifi_ap_record_t *ap = &snapshot->records[i];

        memcpy(&data[offset], ap->bssid, 6);
        offset += 6;

        data[offset++] = (uint8_t)ap->rssi;
        data[offset++] = ap->primary;
        data[offset++] = (uint8_t)ap->second;
        data[offset++] = (uint8_t)ap->authmode;

        size_t ssid_len = strnlen(
            (const char *)ap->ssid, MAX_SSID_LEN);

        data[offset++] = (uint8_t)ssid_len;

        memcpy(&data[offset], ap->ssid, ssid_len);
        offset += ssid_len;
    }

    *len = offset;
    
    encode_frame_length(data, *len - APP_FRAME_HEADER_SIZE);

    return ESP_OK;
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
    };

    /* If scheduling fails, skip */
    wifi_server_send_request(&req);
}

static void update_mgmt(void)
{
    wifi_mgmt_measurement_t *sample = NULL;

    while (xQueueReceive(wifi_mgmt_queue, &sample, 0) == pdTRUE) {

        if (sample == NULL) {
            continue;
        }

        if (application_session.status == APPLICATION_AUTH_STATUS) {
            release_mgmt(sample);
            continue;
        }

        if (application_session.pending_mgmt != NULL) {
            release_mgmt(application_session.pending_mgmt);
        }

        application_session.pending_mgmt = sample;
    }
}

static void release_mgmt(wifi_mgmt_measurement_t *sample)
{
    if (sample == NULL) {
        return;
    }

    if (wifi_server_free_mgmt_sample(sample) != ESP_OK) {
        // TODO
    }
}

static esp_err_t application_encode_mgmt(wifi_mgmt_measurement_t *sample, uint8_t *data, int datasize, int *len)
{
    enum {
        MGMT_FIXED_SIZE = 56,
    };

    if (sample == NULL || data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (sample->ssid_len > WIFI_SSID_MAX_LEN ||
        sample->rsn_len > WIFI_RSN_MAX_LEN) {
        return ESP_ERR_INVALID_SIZE;
    }

    const size_t required_size =
        APP_FRAME_HEADER_SIZE +
        MGMT_FIXED_SIZE +
        sample->ssid_len +
        sample->rsn_len;

    if (datasize < required_size) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t offset = APP_FRAME_HEADER_SIZE;

    data[offset++] = APPLICATION_MESSAGE_MEAS;
    data[offset++] = APPLICATION_MESSAGE_MEAS_MGMT;

    memcpy(&data[offset], &application_session.session_id, 4);
    offset += 4;

    memcpy(&data[offset], &sample->timestamp_us, 8);
    offset += 8;

    memcpy(&data[offset], &sample->id, 8);
    offset += 8;

    data[offset++] = (uint8_t)sample->type;

    memcpy(&data[offset], sample->receiver, 6);
    offset += 6;

    memcpy(&data[offset], sample->transmitter, 6);
    offset += 6;

    memcpy(&data[offset], sample->bssid, 6);
    offset += 6;

    memcpy(&data[offset], &sample->frame_control, 2);
    offset += 2;

    memcpy(&data[offset], &sample->sequence_number, 2);
    offset += 2;

    memcpy(&data[offset], &sample->reason_code, 2);
    offset += 2;

    memcpy(&data[offset], &sample->beacon_interval, 2);
    offset += 2;

    /* SSID */
    data[offset++] = sample->ssid_len;

    memcpy(&data[offset], sample->ssid, sample->ssid_len);
    offset += sample->ssid_len;

    /* RSN */
    data[offset++] = (uint8_t)(sample->rsn_original_len);
    data[offset++] = (uint8_t)(sample->rsn_original_len >> 8);

    data[offset++] = sample->rsn_truncated ? 1 : 0;
    data[offset++] = sample->rsn_len;

    memcpy(&data[offset], sample->rsn, sample->rsn_len);
    offset += sample->rsn_len;

    /*
     * RX metadata:
     */
    /* [rssi:1][channel(4)+secondary_channel(4):1] */
    data[offset++] = (uint8_t)sample->rssi;
    data[offset++] = sample->channels;

    *len = offset;

    encode_frame_length(
        data,
        *len - APP_FRAME_HEADER_SIZE
    );

    return ESP_OK;
}

static esp_err_t process_mgmt_sample(raw_network_data_t *packet)
{
    if (application_session.pending_mgmt == NULL) {
        return ESP_ERR_NOT_FOUND;
    }

    esp_err_t err = application_encode_mgmt(
        application_session.pending_mgmt,
        packet->data,
        sizeof(packet->data),
        &packet->len
    );

    release_mgmt(application_session.pending_mgmt);
    application_session.pending_mgmt = NULL;

    return err;
}
