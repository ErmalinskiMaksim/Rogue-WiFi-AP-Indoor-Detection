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

/* Encoding */
#define CSI_FIXED_SIZE 42
#define CSI_MAX_PACKET_SIZE (CSI_FIXED_SIZE + CONFIG_CSI_MAX_LEN)
#define SNAPSHOT_FIXED_SIZE 24
#define SNAPSHOT_AP_FIXED_SIZE 14
#define SNAPSHOT_AP_MAX_SIZE SNAPSHOT_AP_FIXED_SIZE + WIFI_SSID_MAX_LEN
#define MGMT_FIXED_SIZE 58

/* Snapshot encoding */
// TODO: make a separate file for that garbage
#define APPLICATION_AP_FLAG_11B           (1U << 0)
#define APPLICATION_AP_FLAG_11G           (1U << 1)
#define APPLICATION_AP_FLAG_11N           (1U << 2)
#define APPLICATION_AP_FLAG_LR            (1U << 3)
#define APPLICATION_AP_FLAG_11A           (1U << 4)
#define APPLICATION_AP_FLAG_11AC          (1U << 5)
#define APPLICATION_AP_FLAG_11AX          (1U << 6)
#define APPLICATION_AP_FLAG_WPS           (1U << 7)
#define APPLICATION_AP_FLAG_FTM_RESPONDER (1U << 8)
#define APPLICATION_AP_FLAG_FTM_INITIATOR (1U << 9)
#define APPLICATION_AP_FLAG_AKM_DPP       (1U << 10)

typedef enum {
    APPLICATION_INACTIVE_STATUS,
    APPLICATION_AUTH_STATUS,
    APPLICATION_ACTIVE_STATUS
} application_status_t;

typedef enum {
    APPLICATION_SYNC_SCHEDULED,
    APPLICATION_SYNC_REQUEST_SENT,
    APPLICATION_SYNC_RESPONSE_RECEIVED,
    APPLICATION_SYNC_REPORT_SENT
} application_sync_state_t;

typedef enum {
    APPLICATION_SYNC_OP_REQUEST = 0,
    APPLICATION_SYNC_OP_RESPONSE = 1,
    APPLICATION_SYNC_OP_REPORT = 2
} application_sync_op_t;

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
static esp_err_t send_sync_report(raw_network_data *packet);
static void application_schedule_sync(void);
static void process_sync_rx(raw_network_data_t *packet);
static esp_err_t application_encode_sync(
        application_sync_op_t op, int64_t time, uint8_t *data, int datasize, int *len);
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
static esp_err_t process_csi_sample(raw_network_data_t *packet, uint64_t *id);
static void release_csi(wifi_csi_measurement_t *sample);
static esp_err_t application_encode_csi(
        wifi_csi_measurement_t *sample, uint8_t *data, int datasize, int *len, const uint64_t *id);

/* Snapshots */
static void update_wifi_snapshots(void);
static esp_err_t process_wifi_snapshot(raw_network_data_t *packet, uint64_t *id);
static void release_snapshot(wifi_snapshot_t *snapshot);
static esp_err_t application_encode_snapshot(
        wifi_snapshot_t *snapshot, uint8_t *data, int datasize, int *len, const uint64_t *id);
static uint8_t application_encode_snapshot_authmode(wifi_auth_mode_t authmode);
static uint16_t application_encode_snapshot_flags(const wifi_ap_record_t *ap);
static application_cipher_t application_encode_snapshot_cipher(wifi_cipher_type_t cipher);
static void application_request_snapshot(void);

/* MGMT */
static void update_mgmt(void);
static esp_err_t process_mgmt_sample(raw_network_data_t *packet, uint64_t *id);
static void release_mgmt(wifi_mgmt_measurement_t *sample);
static esp_err_t application_encode_mgmt(
        wifi_mgmt_measurement_t *sample, uint8_t *data, int datasize, int *len, const uint64_t *id);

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
    static uint64_t meas_id = 0;
    if (!packet) {
        return ESP_ERR_INVALID_ARG;
    }

    packet->len = 0;

    if (application_session.status == APPLICATION_AUTH_STATUS) {
        return request_auth(packet);
    }

    if (application_session.sync.state == APPLICATION_SYNC_SCHEDULED) {
        return request_sync(packet);
    } else if (application_session.sync.state == APPLICATION_SYNC_RESPONSE_RECEIVED) {
        return send_sync_report(packet);
    }
    /* Snapshots have high priority */
    if (application_session.pending_snapshot) {
        return process_wifi_snapshot(packet, &meas_id);
    }
    /* Lowest priority */
    if (application_session.pending_csi) {
        return process_csi_sample(packet, &meas_id);
    }
    if (application_session.pending_mgmt) {
        return process_mgmt_sample(packet, &meas_id);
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
        APPLICATION_SYNC_OP_REQUEST,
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

static esp_err_t send_sync_report(raw_network_data_t *packet)
{
    esp_err_t err = application_encode_sync(
        APPLICATION_SYNC_OP_REPORT,
        application_session.sync.rtt_us,
        packet->data,
        sizeof(packet->data),
        &packet->len
    );
    
    if (err == ESP_OK) {
        application_session.sync.state = 
            APPLICATION_SYNC_REPORT_SENT;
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

static esp_err_t application_encode_sync(
        application_sync_op_t op, int64_t time, uint8_t *data, int datasize, int *len)
{
    /* [length_payload:4]
     * [[cmd_type:1][cmd_op:1][session_id:4]]
     * [time (either a timestamp during request or RTT):8]  
     * Total size: 14 bytes + 4 header
     * */ 

    const int required_size = 14;

    if (data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (datasize < required_size + APPLICATION_FRAME_HEADER_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    encode_frame_length(data, required_size);

    uint16_t offset = APPLICATION_FRAME_HEADER_SIZE;

    data[offset++] = APPLICATION_MESSAGE_SYNC;
    data[offset++] = op;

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
        || packet->data[1] != APPLICATION_SYNC_OP_RESPONSE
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

    if (datasize < AUTH_PAYLOAD_SIZE + APPLICATION_FRAME_HEADER_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t mac[6];

    esp_err_t err = esp_wifi_get_mac(WIFI_IF_STA, mac);
    if (err != ESP_OK) {
        return err;
    }

    encode_frame_length(data, AUTH_PAYLOAD_SIZE);

    uint16_t offset = APPLICATION_FRAME_HEADER_SIZE;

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
static esp_err_t process_csi_sample(raw_network_data_t *packet, uint64_t *id)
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
        &packet->len,
        id
    );

    if (err == ESP_OK)
        id++;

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
static esp_err_t application_encode_csi(wifi_csi_measurement_t *sample, uint8_t *data, int datasize, int *len, const uint64_t *id)
{
    /* Packet format (size = 42-654 bytes + 4 byte header)
     * [payload_length:4]
     * [[cmd_type:1][cmd_op:1][session_id:4]]
     * [time:8][id:8][mac:6][compensation_gain:4(float)][agc_gain:1][fft_gain:1]
     * [rssi:1][rate(5)+sig_mode(2)+cwb(1):1][mcs(7)+smoothing(1):1]
     * [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1]
     * [noise_floor:1][ampdu_cnt:1][channel(4)+secondary_channel(4):1]
     * [len:2][data:0-612]
     * */

    if (sample == NULL || data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    if (sample->len > CONFIG_CSI_MAX_LEN) {
        return ESP_ERR_INVALID_SIZE;
    }

    if (datasize < CSI_FIXED_SIZE + APPLICATION_FRAME_HEADER_SIZE + sample->len) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t offset = APPLICATION_FRAME_HEADER_SIZE;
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
    memcpy(&data[offset], id, sizeof(*id));
    offset += sizeof(*id);
    /* [mac:6] */
    memcpy(&data[offset], &sample->mac, sizeof(sample->mac));
    offset += sizeof(sample->mac);
    /* [compensation_gain:4(float)] */
    memcpy(&data[offset], &sample->gain.compensation_gain, 
            sizeof(sample->gain.compensation_gain));
    offset += sizeof(sample->gain.compensation_gain);
    /* [agc_gain:1] */
    data[offset++] = sample->gain.agc_gain;
    /* [fft_gain:1] */
    data[offset++] = (uint8_t)(sample->gain.fft_gain);
    /* [rssi:1] */
    data[offset++] = sample->metadata.rssi;
    /* [rate(5)+sig_mode(2)+cwb(1):1] */
    data[offset++] = ((sample->metadata.rate & 0x1F) << 3)
        | ((sample->metadata.sig_mode & 0x03) << 1)
        | (sample->metadata.cwb & 0x01);
    /* [mcs(7)+smoothing(1):1] */
    data[offset++] = ((sample->metadata.mcs & 0x7F) << 1)
        | (sample->metadata.smoothing & 0x01);
    /* [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1] */
    data[offset++] = ((sample->metadata.not_sounding & 0x01) << 5)
        | ((sample->metadata.aggregation & 0x03) << 3)
        | ((sample->metadata.stbc & 0x01) << 2)
        | ((sample->metadata.fec_coding & 0x01) << 1)
        | (sample->metadata.sgi & 0x01);
    /* [noise_floor:1] */
    data[offset++] = sample->metadata.noise_floor;
    /* [ampdu_cnt:1] */
    data[offset++] = sample->metadata.ampdu_cnt;
    /* [channel(4)+secondary_channel(4):1] */
    data[offset++] = ((sample->metadata.channel & 0x0F) << 4)
        | (sample->metadata.secondary_channel & 0x0F);
    /* [len:2] */
    memcpy(&data[offset], &sample->len, sizeof(sample->len));
    offset += sizeof(sample->len);
    /* [data:0-612] */
    memcpy(&data[offset], &sample->data, sample->len);
    offset += sample->len;

    *len = offset;
    encode_frame_length(data, *len - APPLICATION_FRAME_HEADER_SIZE);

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
static esp_err_t process_wifi_snapshot(raw_network_data_t *packet, uint64_t *id)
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
        &packet->len,
        id
    );

    if (err == ESP_OK)
        id++;

    /* The serializer must have finished copying every
     * field before this buffer is returned to the pool.
     */
    release_snapshot(application_session.pending_snapshot);
    application_session.pending_snapshot = NULL;

    return err;
}

static esp_err_t application_encode_snapshot(wifi_snapshot_t *snapshot, uint8_t *data, int datasize, int *len, const uint64_t *id)
{
    /* Packet format (size = 24- + 4 byte header)
     * [payload_length:4]
     * [[cmd_type:1][cmd_op:1][session_id:4]]
     * [time:8][id:8][count:2]
     * [[bssid_i:6][rssi_i:1][channel_i(4)+channel_secondary_i(4):1][auth_mode_i:1]
     * [pairwise_cipher_i:1][groupwise_cipher_i:1][flags:2][ssid_len_i:1][ssid_i:0-32]:0-844]
     * */

    if (snapshot == NULL || data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    /* size validation */
    size_t required_size = APPLICATION_FRAME_HEADER_SIZE + SNAPSHOT_FIXED_SIZE;
    for (uint16_t i = 0; i < snapshot->count; ++i) {
        size_t ssid_len = strnlen(
            (const char *)snapshot->records[i].ssid,
            WIFI_SSID_MAX_LEN
        );

        required_size += SNAPSHOT_AP_FIXED_SIZE + ssid_len;
    }

    if ((size_t)datasize < required_size) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t offset = APPLICATION_FRAME_HEADER_SIZE;

    /* [cmd_type:1] */
    data[offset++] = APPLICATION_MESSAGE_MEAS;
    /* [cmd_op:1] */
    data[offset++] = APPLICATION_MESSAGE_MEAS_SNAPSHOT;
    /* [session_id:4] */
    memcpy(&data[offset], &application_session.session_id, sizeof(application_session.session_id));
    offset += sizeof(application_session.session_id);
    /* [time:8] */
    memcpy(&data[offset], &snapshot->timestamp_us, sizeof(snapshot->timestamp_us));
    offset += sizeof(snapshot->timestamp_us);
    /* [id:8] */
    memcpy(&data[offset], id, sizeof(*id));
    offset += sizeof(*id);
    /* [count:2] */
    uint16_t count = snapshot->count;
    memcpy(&data[offset], &count, sizeof(snapshot->count));
    offset += sizeof(snapshot->count);
    /* snapshots: 0-20 */
    for (uint16_t i = 0; i < count; ++i) {
        const wifi_ap_record_t *ap = &snapshot->records[i];
        /* [bssid_i:6] */
        memcpy(&data[offset], ap->bssid, sizeof(ap->bssid));
        offset += sizeof(ap->bssid);
        /* [rssi_i:1] */
        data[offset++] = (uint8_t)ap->rssi;
        /* [channel_i(4) + channel_secondary_i(4):1]*/
        data[offset++] = ((ap->primary & 0x0F) << 4)
            | ((uint8_t)ap->second & 0x0F);
        /* [auth_mode_i:1] */
        data[offset++] = application_encode_snapshot_authmode(ap->authmode);
        /* [pairwise_cipher_i:1] */
        data[offset++] = (uint8_t)application_encode_snapshot_cipher(ap->pairwise_cipher);
        /* [group_cipher_i:1] */
        data[offset++] = (uint8_t)application_encode_snapshot_cipher(ap->group_cipher);
        /* [flags_i:2] */
        uint16_t flags = application_encode_snapshot_flags(ap);
        data[offset++] = (uint8_t)(flags & 0xFF);
        data[offset++] = (uint8_t)(flags >> 8);
        /* [ssid_len_i:1] */
        size_t ssid_len = strnlen(
            (const char *)ap->ssid, WIFI_SSID_MAX_LEN);
        data[offset++] = (uint8_t)ssid_len;
        /* [ssid_i:0-32] */
        memcpy(&data[offset], ap->ssid, ssid_len);
        offset += ssid_len;
    }

    *len = offset;
    
    encode_frame_length(data, *len - APPLICATION_FRAME_HEADER_SIZE);

    return ESP_OK;
}

/* A helper that encodes wifi security data into an inner representation */
static uint8_t application_encode_snapshot_authmode(wifi_auth_mode_t authmode)
{
    enum {
        WIFI_AUTH_OPEN              = 0u,
        WIFI_AUTH_WEP               = 1u,
        WIFI_AUTH_WPA_PSK           = 2u,
        WIFI_AUTH_WPA2_PSK          = 3u,
        WIFI_AUTH_WPA_WPA2_PSK      = 4u,
        WIFI_AUTH_ENTERPRISE        = 5u,
        WIFI_AUTH_WPA2_ENTERPRISE   = 6u,
        WIFI_AUTH_WPA3_PSK          = 7u,
        WIFI_AUTH_WPA2_WPA3_PSK     = 8u,
        WIFI_AUTH_WAPI_PSK          = 9u,
        WIFI_AUTH_OWE               = 10u,
        WIFI_AUTH_WPA3_ENTERPRISE   = 11u,
        WIFI_AUTH_WPA3_ENTERPRISE_192 = 12u,
        WIFI_AUTH_UNKNOWN = 255u
    };

    switch (authmode) {
        case WIFI_AUTH_OPEN:
            return WIFI_AUTH_OPEN;

        case WIFI_AUTH_WEP:
            return WIFI_AUTH_WEP;

        case WIFI_AUTH_WPA_PSK:
            return WIFI_AUTH_WPA_PSK;

        case WIFI_AUTH_WPA2_PSK:
            return WIFI_AUTH_WPA2_PSK;

        case WIFI_AUTH_WPA_WPA2_PSK:
            return WIFI_AUTH_WPA_WPA2_PSK;

        case WIFI_AUTH_ENTERPRISE:
            return WIFI_AUTH_ENTERPRISE;

        case WIFI_AUTH_WPA2_ENTERPRISE:
            return WIFI_AUTH_WPA2_ENTERPRISE;

        case WIFI_AUTH_WPA3_PSK:
            return WIFI_AUTH_WPA3_PSK;

        case WIFI_AUTH_WPA2_WPA3_PSK:
            return WIFI_AUTH_WPA2_WPA3_PSK;

        case WIFI_AUTH_WAPI_PSK:
            return WIFI_AUTH_WAPI_PSK;

        // case WIFI_AUTH_OWE:
        //     return WIFI_AUTH_OWE;

        // case WIFI_AUTH_WPA3_ENT_192:
        //     return WIFI_AUTH_WPA3_ENTERPRISE_192;

        case WIFI_AUTH_WPA3_ENTERPRISE:
            return WIFI_AUTH_WPA3_ENTERPRISE;

        default:
            return WIFI_AUTH_UNKNOWN;
    }
}

static application_cipher_t application_encode_snapshot_cipher(wifi_cipher_type_t cipher)
{
    enum {
        APPLICATION_CIPHER_NONE          = 0x00,
        APPLICATION_CIPHER_WEP40         = 0x01,
        APPLICATION_CIPHER_WEP104        = 0x02,
        APPLICATION_CIPHER_TKIP          = 0x03,
        APPLICATION_CIPHER_CCMP           = 0x04,
        APPLICATION_CIPHER_TKIP_CCMP     = 0x05,
        APPLICATION_CIPHER_AES_CMAC128  = 0x06,
        APPLICATION_CIPHER_SMS4         = 0x07,
        APPLICATION_CIPHER_GCMP         = 0x08,
        APPLICATION_CIPHER_GCMP256      = 0x09,
        APPLICATION_CIPHER_AES_GMAC128  = 0x0A,
        APPLICATION_CIPHER_AES_GMAC256  = 0x0B,
        APPLICATION_CIPHER_UNKNOWN      = 0x0F,
    };
    switch (cipher) {
        case WIFI_CIPHER_TYPE_NONE:
            return APPLICATION_CIPHER_NONE;

        case WIFI_CIPHER_TYPE_WEP40:
            return APPLICATION_CIPHER_WEP40;

        case WIFI_CIPHER_TYPE_WEP104:
            return APPLICATION_CIPHER_WEP104;

        case WIFI_CIPHER_TYPE_TKIP:
            return APPLICATION_CIPHER_TKIP;

        case WIFI_CIPHER_TYPE_CCMP:
            return APPLICATION_CIPHER_CCMP;

        case WIFI_CIPHER_TYPE_TKIP_CCMP:
            return APPLICATION_CIPHER_TKIP_CCMP;

        case WIFI_CIPHER_TYPE_AES_CMAC128:
            return APPLICATION_CIPHER_AES_CMAC128;

        case WIFI_CIPHER_TYPE_SMS4:
            return APPLICATION_CIPHER_SMS4;

        case WIFI_CIPHER_TYPE_GCMP:
            return APPLICATION_CIPHER_GCMP;

        case WIFI_CIPHER_TYPE_GCMP256:
            return APPLICATION_CIPHER_GCMP256;

        case WIFI_CIPHER_TYPE_AES_GMAC128:
            return APPLICATION_CIPHER_AES_GMAC128;

        case WIFI_CIPHER_TYPE_AES_GMAC256:
            return APPLICATION_CIPHER_AES_GMAC256;

        case WIFI_CIPHER_TYPE_UNKNOWN:
        default:
            return APPLICATION_CIPHER_UNKNOWN;
    }
}

static uint16_t application_encode_snapshot_flags(const wifi_ap_record_t *ap)
{
    uint16_t flags = 0;

    flags |= ap->phy_11b          ? APPLICATION_AP_FLAG_11B           : 0;
    flags |= ap->phy_11g          ? APPLICATION_AP_FLAG_11G           : 0;
    flags |= ap->phy_11n          ? APPLICATION_AP_FLAG_11N           : 0;
    flags |= ap->phy_lr           ? APPLICATION_AP_FLAG_LR            : 0;
    flags |= ap->phy_11a          ? APPLICATION_AP_FLAG_11A           : 0;
    flags |= ap->phy_11ac         ? APPLICATION_AP_FLAG_11AC          : 0;
    flags |= ap->phy_11ax         ? APPLICATION_AP_FLAG_11AX          : 0;
    flags |= ap->wps              ? APPLICATION_AP_FLAG_WPS           : 0;
    flags |= ap->ftm_responder    ? APPLICATION_AP_FLAG_FTM_RESPONDER : 0;
    flags |= ap->ftm_initiator    ? APPLICATION_AP_FLAG_FTM_INITIATOR : 0;
    flags |= ap->akm_dpp          ? APPLICATION_AP_FLAG_AKM_DPP       : 0;

    return flags;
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

static esp_err_t application_encode_mgmt(wifi_mgmt_measurement_t *sample, uint8_t *data, int datasize, int *len, const uint64_t *id)
{
    /* Packet format (size = 58-345 bytes + 4 byte header)
     * [payload_length:4]
     * [[cmd_type:1][cmd_op:1][session_id:4]]
     * [time:8][id:8][type:1][receiver:6][transmitter:6][bssid:6]
     * [frame_control:2][seq_num:2][reason_code:2][beacon_interval:2]
     * [rssi:1][rate(5)+sig_mode(2)+cwb(1):1][mcs(7)+smoothing(1):1]
     * [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1]
     * [noise_floor:1][ampdu_cnt:1][channel(4)+secondary_channel(4):1]
     * [ssid_len:1][ssid:0-32][rsn_len:1][rsn:0-255]
     * */

    if (sample == NULL || data == NULL || len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *len = 0;

    /* No RSN length check */
    if (sample->ssid_len > WIFI_SSID_MAX_LEN) {
        return ESP_ERR_INVALID_SIZE;
    }

    const size_t required_size =
        APPLICATION_FRAME_HEADER_SIZE +
        MGMT_FIXED_SIZE +
        sample->ssid_len +
        sample->rsn_len;

    if (datasize < required_size) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t offset = APPLICATION_FRAME_HEADER_SIZE;
    /* [cmd_type:1] */
    data[offset++] = APPLICATION_MESSAGE_MEAS;
    /* [cmd_op:1] */
    data[offset++] = APPLICATION_MESSAGE_MEAS_MGMT;
    /* [session_id:4] */
    memcpy(&data[offset], &application_session.session_id, sizeof(application_session.session_id));
    offset += sizeof(application_session.session_id);
    /* [time:8] */
    memcpy(&data[offset], &sample->timestamp_us, sizeof(sample->timestamp_us));
    offset += sizeof(sample->timestamp_us);
    /* [id:8] */
    memcpy(&data[offset], id, sizeof(*id));
    offset += sizeof(*id);
    /* [type:1] */
    data[offset++] = (uint8_t)sample->type;
    /* [receiver:6] */
    memcpy(&data[offset], sample->receiver, sizeof(sample->receiver));
    offset += sizeof(sample->receiver);
    /* [transmitter:6] */
    memcpy(&data[offset], sample->transmitter, sizeof(sample->transmitter));
    offset += sizeof(sample->transmitter);
    /* [bssid:6] */
    memcpy(&data[offset], sample->bssid, sizeof(sample->bssid));
    offset += sizeof(sample->bssid);
    /* [frame_control:2] */
    memcpy(&data[offset], &sample->frame_control, sizeof(sample->frame_control));
    offset += sizeof(sample->frame_control);
    /* [seq_num:2] */
    memcpy(&data[offset], &sample->sequence_number, sizeof(sample->sequence_number));
    offset += sizeof(sample->sequence_number);
    /* [reason_code:2] */
    memcpy(&data[offset], &sample->reason_code, sizeof(sample->reason_code));
    offset += sizeof(sample->reason_code);
    /* [beacon_interval:2] */
    memcpy(&data[offset], &sample->beacon_interval, sizeof(sample->beacon_interval));
    offset += sizeof(sample->beacon_interval);
    /* [rssi:1] */
    data[offset++] = sample->metadata.rssi;
    /* [rate(5)+sig_mode(2)+cwb(1):1] */
    data[offset++] = ((sample->metadata.rate & 0x1F) << 3)
        | ((sample->metadata.sig_mode & 0x03) << 1)
        | (sample->metadata.cwb & 0x01);
    /* [mcs(7)+smoothing(1):1] */
    data[offset++] = ((sample->metadata.mcs & 0x7F) << 1)
        | (sample->metadata.smoothing & 0x01);
    /* [not_sounding(1)+aggregation(2)+stbc(1)+fec_coding(1)+sgi(1):1] */
    data[offset++] = ((sample->metadata.not_sounding & 0x01) << 5)
        | ((sample->metadata.aggregation & 0x03) << 3)
        | ((sample->metadata.stbc & 0x01) << 2)
        | ((sample->metadata.fec_coding & 0x01) << 1)
        | (sample->metadata.sgi & 0x01);
    /* [noise_floor:1] */
    data[offset++] = sample->metadata.noise_floor;
    /* [ampdu_cnt:1] */
    data[offset++] = sample->metadata.ampdu_cnt;
    /* [channel(4)+secondary_channel(4):1] */
    data[offset++] = ((sample->metadata.channel & 0x0F) << 4)
        | (sample->metadata.secondary_channel & 0x0F);
    /* [ssid_len:1] */
    data[offset++] = sample->ssid_len;
    /* [ssid:0-32] */
    memcpy(&data[offset], sample->ssid, sample->ssid_len);
    offset += sample->ssid_len;
    /* [rsn_len:1] */
    data[offset++] = sample->rsn_len;
    /* [rsn:0-255] */
    memcpy(&data[offset], sample->rsn, sample->rsn_len);
    offset += sample->rsn_len;

    *len = offset;

    encode_frame_length(data, *len - APPLICATION_FRAME_HEADER_SIZE);

    return ESP_OK;
}

static esp_err_t process_mgmt_sample(raw_network_data_t *packet, uint64_t *id)
{
    if (application_session.pending_mgmt == NULL) {
        return ESP_ERR_NOT_FOUND;
    }

    esp_err_t err = application_encode_mgmt(
        application_session.pending_mgmt,
        packet->data,
        sizeof(packet->data),
        &packet->len,
        id
    );

    if (err == ESP_OK)
        id++;

    release_mgmt(application_session.pending_mgmt);
    application_session.pending_mgmt = NULL;

    return err;
}
