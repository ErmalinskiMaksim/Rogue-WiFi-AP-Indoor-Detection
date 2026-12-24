#include "common.h"

#include "esp_wifi.h"
#include "esp_mac.h"
#include "mdns.h"
#include "lwip/sockets.h"   
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>
#include "esp_tls.h"
#include "esp_tls_errors.h"

#include "conn_coordinator.h"
#include "reconnect_manager.h"
#include "application_layer.h"


/* Connection coordinator settings */
#define CONN_EVT_QUEUE_LENGTH 16
#define CONN_TASK_STACK_SIZE  6144
#define CONN_TASK_PRIORITY    5

/* DNS settings */
#define MAX_DNS_RECORDS_TO_QUERY 5

/* TCP/TLS settings */
#define TCP_PORT 6767
#define MAX_TLS_CONNECT_TIMEOUT_MS          5000
#define MAX_TLS_RX_PACKETS_PER_ITERATION    4
#define MAX_TLS_TX_PACKETS_PER_ITERATION    12
#define TLS_MAX_RX_BUFFER_SIZE              128
#define TLS_RX_BUFFER_SIZE      (2 * (APPLICATION_FRAME_HEADER_SIZE + TLS_MAX_RX_BUFFER_SIZE))

/* Reconnect manager settings */
#define MAX_WIFI_RECONNECT_BACKOFF_MS   32000
#define MAX_DNS_RECONNECT_BACKOFF_MS    32000
#define MAX_TLS_RECONNECT_BACKOFF_MS    32000
#define MAX_APP_RECONNECT_BACKOFF_MS    32000
#define MAX_WIFI_RECONNECT_ATTEMPTS     10
#define MAX_DNS_RECONNECT_ATTEMPTS      10
#define MAX_TLS_RECONNECT_ATTEMPTS      10
#define MAX_APP_RECONNECT_ATTEMPTS      10

/* Connection coordinator realted */

/* Connection manager FSM states */
typedef enum {
    WAITING_FOR_WIFI_CREDS_STATUS,
    WIFI_CONNECTING_STATUS,
    WIFI_CONNECTED_STATUS,  
    TLS_CONNECTING_STATUS,
    TLS_CONNECTED_STATUS,   
    APPLICATION_LAYER_CONNECTED_STATUS
} conn_state_t;

/* TCP/TLS related */

/* TLS session FSM */
typedef enum {
    TLS_SESSION_INACTIVE,
    TLS_SESSION_CONNECTING,
    TLS_SESSION_ACTIVE
} tls_session_status_t;

/* FSM of a TLS_SESSION_CONNECTING state */
typedef enum {
    TLS_CONNECT_PENDING,
    TLS_CONNECT_ESTABLISHED,
    TLS_CONNECT_FAILED
} tls_connect_check_t;

/* IO TLS operations that TLS library demands before 
 * performing TLS read or write.
 * */
typedef enum {
    TLS_IO_WAIT_NONE,
    TLS_IO_WAIT_READ,
    TLS_IO_WAIT_WRITE
} tls_io_wait_t;

/* Internal TLS socket state that helps determine 
 * if it has been successfully connected (asynchronously)
 * */
typedef enum {
    TLS_SOCKET_ERROR = -1,
    TLS_SOCKET_NOT_READY = 0,
    TLS_SOCKET_READY = 1
} tls_socket_ready_t;

/* IO TLS operations that failed and must be rescheduled
 * due to TLS library demands
 * */
typedef enum {
    TLS_IO_READ_PENDING,
    TLS_IO_WRITE_PENDING,
    TLS_IO_NONE_PENDING
} tls_io_pending_t;

/* TCP endpoint */
typedef struct {
    uint16_t port;
    bool valid;
} tcp_station_endpoint_t;

/* Broad TX state that describes the progress of 
 * sending out a packet (received from application layer)
 * via TLS
 * */
typedef struct {
    raw_network_data_t packet;
    int offset; /* Offset into packet */
    bool pending; /* Application layer */
    tls_io_wait_t wait; /* TLS layer */
} tls_tx_state_t;

/* TLS RX state */
typedef struct {
    tls_io_wait_t wait; /* TLS layer */
} tls_rx_state_t;

/* TLS RX stream state */
typedef struct {
    uint8_t data[TLS_RX_BUFFER_SIZE];
    size_t used;
} tls_rx_stream_t;

/* Complete TLS session state */
typedef struct {
    tcp_station_endpoint_t ep;
    char hostname[128];
    esp_tls_t *tls;
    TickType_t connecting_deadline;
    tls_session_status_t status;
    tls_io_pending_t io_op_pending;
    tls_rx_state_t rx_state;
    tls_tx_state_t tx_state;
    tls_rx_stream_t rx_stream;
} tls_session_t;

/* Reconnect manager related */

/* All reconnect manager grouped into a struct */
typedef struct {
    reconnect_t wifi;
    reconnect_t dns;
    reconnect_t tls;
    reconnect_t app;
} connection_retries_t;

/* DNS related */

/* Complete state of DNS session */
typedef struct {
    bool started;
} dns_session_t;

/* Application layer related */

/* Application layer session FSM */
typedef enum {
    APPLICATION_SESSION_INACTIVE,
    APPLICATION_SESSION_CONNECTING,
    APPLICATION_SESSION_ACTIVE
} app_session_status_t;

/* Complete state of application layer session */
typedef struct {
    app_session_status_t status;
} app_session_t;

/* External event queue */
static QueueHandle_t conn_evt_queue;

/* Connection coordinator state */
static conn_state_t conn_status = WAITING_FOR_WIFI_CREDS_STATUS;

/* Reconnect manager state */
static connection_retries_t conn_reconnect;

/* WiFi credentials */
extern const uint8_t wifi_credentials_start[]
    asm("_binary_wifi_creds_start");

extern const uint8_t wifi_credentials_end[]
    asm("_binary_wifi_creds_end");

/* DNS session state */
static dns_session_t dns_session = { .started = false, };

/* TLS session state */
static tls_session_t tls_session = { 
    .ep = { .port = 0, .valid = false, },
    .hostname = "_rwfapd_station.local",
    .tls = NULL,
    .status= TLS_SESSION_INACTIVE,
    .io_op_pending = TLS_IO_NONE_PENDING,
    .rx_state = { .wait = TLS_IO_WAIT_NONE, },
    .tx_state = { .wait = TLS_IO_WAIT_NONE, },
    .rx_stream = { .used = 0, .data = {0}, },
};

/* CA certificate */
extern const uint8_t ca_crt_start[]
    asm("_binary_ca_crt_start");
extern const uint8_t ca_crt_end[]
    asm("_binary_ca_crt_end");

/* Anchor certificate */
extern const uint8_t anchor_crt_start[]
    asm("_binary_anchor_crt_start");
extern const uint8_t anchor_crt_end[]
    asm("_binary_anchor_crt_end");

/* Anchor private key */
extern const uint8_t anchor_key_start[]
    asm("_binary_anchor_key_start");
extern const uint8_t anchor_key_end[]
    asm("_binary_anchor_key_end");

/* TLS persistent config */
static esp_tls_cfg_t tls_cfg =  {
        /* Verifies the station */
        .cacert_buf = ca_crt_start,
        .cacert_bytes = 0,
        /* Authenticates anchor to the station */
        .clientcert_buf = anchor_crt_start,
        .clientcert_bytes = 0,
        /* Anchor private key */
        .clientkey_buf = anchor_key_start,
        .clientkey_bytes = 0,

        .skip_common_name = false,
        .timeout_ms = 5000,
};

/* Application layer session state */
static app_session_t app_session = {
    .status = APPLICATION_SESSION_INACTIVE,
};

/* Provisioning */
static esp_err_t wifi_clean_connect(void);
static esp_err_t make_wifi_config(wifi_credentials_t *creds, wifi_config_t *cfg);
static esp_err_t get_wifi_credentials(wifi_credentials_t* creds);

/* Reconnecting logic */
static void try_reconnect_wifi(reconnect_t *wifi);
static void try_reconnect_dns(reconnect_t *dns);
static void try_reconnect_tls(reconnect_t *tls);
static void try_reconnect_app(reconnect_t *app);

/* DNS service management */
static esp_err_t start_dns_service(void);
static esp_err_t restart_dns_service(void);
static void shutdown_dns_service(void);
static esp_err_t try_resolve_dns(void);
static esp_err_t select_dns_host(mdns_result_t *results);
static esp_err_t do_dns_query(mdns_result_t **results);
static bool good_host(mdns_result_t *r);

/* TLS session management */
static esp_err_t start_tls_session(void);
static void shutdown_tls_session(void);
static void run_tls_session(void);
static void do_tls_rx(void);
static void do_tls_tx(void);
static esp_err_t process_rx_bytes(const uint8_t *data, size_t len);
static void run_tls_session_connecting(void);
static tls_connect_check_t check_tls_connect(void);
static tls_socket_ready_t check_tls_socket_ready(tls_io_wait_t wait);
static bool tls_connect_timed_out(void);
static bool good_tls_tx_packet(void);

/* Application layer session management */
static esp_err_t start_application_layer_session(void);
static esp_err_t restart_application_layer_session(void);
static void shutdown_application_layer_session(void);

/* Connection FSM event handlers */
static void dispatch_events(conn_evt_t evt);
/* WiFi*/
static void process_wifi_connect(void);
static void process_wifi_disconnect(void);
static void process_wifi_lost(void);
static void process_got_ip(void);
/* TLS */
static void process_tls_connect(void);
static void process_tls_disconnect(void);
static void process_tls_lost(void);
/* Appllcation layer */
static void process_application_session_connect(void);
static void process_application_session_auth_failed(void);
static void process_application_session_disconnect(void);
static void process_application_session_lost(void);

/* Initialization */
esp_err_t conn_init(void)
{
    if (conn_evt_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    conn_evt_queue = xQueueCreate(
        CONN_EVT_QUEUE_LENGTH,
        sizeof(conn_evt_t));

    if (conn_evt_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    tls_cfg.cacert_bytes =
        (size_t)(ca_crt_end - ca_crt_start);

    tls_cfg.clientcert_bytes =
        (size_t)(anchor_crt_end - anchor_crt_start);

    tls_cfg.clientkey_bytes =
        (size_t)(anchor_key_end - anchor_key_start);

    reconnect_init(&conn_reconnect.wifi, 1000,
        MAX_WIFI_RECONNECT_BACKOFF_MS,
        MAX_WIFI_RECONNECT_ATTEMPTS);

    reconnect_init(&conn_reconnect.dns, 1000,
        MAX_DNS_RECONNECT_BACKOFF_MS,
        MAX_DNS_RECONNECT_ATTEMPTS);

    reconnect_init(&conn_reconnect.tls, 1000,
        MAX_TLS_RECONNECT_BACKOFF_MS,
        MAX_TLS_RECONNECT_ATTEMPTS);

    reconnect_init(&conn_reconnect.app, 1000,
        MAX_APP_RECONNECT_BACKOFF_MS,
        MAX_APP_RECONNECT_ATTEMPTS);

    BaseType_t task_ok = xTaskCreate(
        conn_coordinate,
        "conn_coord",
        CONN_TASK_STACK_SIZE,
        NULL,
        CONN_TASK_PRIORITY,
        NULL);

    if (task_ok != pdPASS) {
        vQueueDelete(conn_evt_queue);
        conn_evt_queue = NULL;
        return ESP_ERR_NO_MEM;
    }

    return wifi_clean_connect();
}

/* Main connection coordination task */
void conn_coordinate (void *param)
{
    conn_evt_t evt;

    while(1) {
        /* Processes external events */
        if (xQueueReceive(conn_evt_queue, &evt, pdMS_TO_TICKS(10))) {
            dispatch_events(evt);
        }

        if (conn_status == TLS_CONNECTED_STATUS
            || conn_status == APPLICATION_LAYER_CONNECTED_STATUS) {
            application_poll();
        }

        /* Processes reconnection logic */
        try_reconnect_wifi(&conn_reconnect.wifi);
        try_reconnect_dns(&conn_reconnect.dns);
        try_reconnect_tls(&conn_reconnect.tls);
        try_reconnect_app(&conn_reconnect.app);

        /* Processes TLS session */
        if (tls_session.status == TLS_SESSION_ACTIVE) { 
            run_tls_session();
        } else if (tls_session.status == TLS_SESSION_CONNECTING) {
            run_tls_session_connecting();
        }
    }

    vTaskDelete(NULL);
}

esp_err_t conn_send_evt(conn_evt_t evt)
{
    if (conn_evt_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (evt < CONN_EVT_WIFI_CONNECTED ||
        evt > CONN_EVT_APPLICATION_SESSION_DISCONNECTED) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xQueueSend(conn_evt_queue, &evt, 0) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

/* Handles connecting to WiFi usign a new config 
 * with provisioned credentials
 * */
static esp_err_t wifi_clean_connect(void)
{
    wifi_credentials_t creds;
    wifi_config_t conf = {0};

    // TODO implement
    esp_err_t err = get_wifi_credentials(&creds);
    if (err != ESP_OK)
        return err;

    err = make_wifi_config(&creds, &conf);
    if (err != ESP_OK)
        return err;

    err = esp_wifi_set_config(WIFI_IF_STA, &conf);
    if (err != ESP_OK)
        return err;

    err = esp_wifi_connect();
    if (err != ESP_OK)
        return err;

    conn_status = WIFI_CONNECTING_STATUS;
    return ESP_OK;
}

/* Turns credentials into a wifi config */
static esp_err_t make_wifi_config(wifi_credentials_t *creds, wifi_config_t *cfg)
{
    if (creds == NULL || cfg == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (creds->ssid_len == 0 ||
        creds->ssid_len > sizeof(cfg->sta.ssid) ||
        creds->pass_len > sizeof(cfg->sta.password)) {
        return ESP_ERR_INVALID_SIZE;
    }

    memset(cfg, 0, sizeof(*cfg));

    memcpy(cfg->sta.ssid, creds->ssid, creds->ssid_len);
    memcpy(cfg->sta.password, creds->pass, creds->pass_len);

    return ESP_OK;
}

/* Reads wifi credentials from memory */
esp_err_t get_wifi_credentials(wifi_credentials_t *creds)
{
    if (creds == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(creds, 0, sizeof(*creds));

    const uint8_t *start = wifi_credentials_start;
    const uint8_t *end = wifi_credentials_end;

    if (end <= start) {
        return ESP_ERR_INVALID_SIZE;
    }

    const uint8_t *newline = memchr(start, '\n', end - start);

    if (newline == NULL) {
        return ESP_ERR_INVALID_SIZE;
    }

    size_t ssid_len = (size_t)(newline - start);

    /* Handle CRLF line endings. */
    if (ssid_len > 0 && start[ssid_len - 1] == '\r') {
        --ssid_len;
    }

    const uint8_t *pass_start = newline + 1;
    size_t pass_len = (size_t)(end - pass_start);

    /* Trim the optional final newline and CRLF. */
    while (pass_len > 0 &&
           (pass_start[pass_len - 1] == '\n' ||
            pass_start[pass_len - 1] == '\r')) {
        --pass_len;
    }

    if (ssid_len == 0 ||
        ssid_len > sizeof(creds->ssid) - 1 ||
        pass_len > sizeof(creds->pass) - 1) {
        return ESP_ERR_INVALID_SIZE;
    }

    /* Reject embedded NULs and additional lines. */
    if (memchr(start, '\0', ssid_len) != NULL ||
        memchr(pass_start, '\0', pass_len) != NULL ||
        memchr(pass_start, '\n', pass_len) != NULL ||
        memchr(pass_start, '\r', pass_len) != NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memcpy(creds->ssid, start, ssid_len);
    memcpy(creds->pass, pass_start, pass_len);

    creds->ssid_len = (uint8_t)ssid_len;
    creds->pass_len = (uint8_t)pass_len;

    return ESP_OK;
}

/* Tries to reconnect to wifi after a failure */
static void try_reconnect_wifi(reconnect_t *wifi)
{
    if (conn_status == WIFI_CONNECTING_STATUS 
            && reconnect_ready(wifi)) {
        /* asynchronous reconnect */
        if (esp_wifi_connect() != ESP_OK) {
            reconnect_failure(wifi);

            if (reconnect_exhausted(wifi)) {
                process_wifi_lost();
            }
        }
    }
}

/* Tries to revive dns after a failure */
static void try_reconnect_dns(reconnect_t *dns)
{
    if (conn_status == TLS_CONNECTING_STATUS) {
        if (!tls_session.ep.valid && reconnect_ready(dns)) {
            /* Tries to revive DNS */
            if (try_resolve_dns() == ESP_OK) {
                reconnect_reset(dns);

            } else {
                reconnect_failure(dns);
                if (reconnect_exhausted(dns)) {
                    reconnect_start(dns);
                }
            }
        }
    }
}

/* Tries to reestablish tls session after a failure */
static void try_reconnect_tls(reconnect_t *tls)
{
    if (conn_status == TLS_CONNECTING_STATUS) {
        if (tls_session.ep.valid 
                && tls_session.status == TLS_SESSION_INACTIVE
                && reconnect_ready(tls)) {
            /* asynchronous reconnect */
            if (start_tls_session() != ESP_OK) {
                reconnect_failure(tls);
                if (reconnect_exhausted(tls)) {
                    process_tls_lost();
                }
            }
        }
    }
}

/* Tries to reestablish app session after a failure */
static void try_reconnect_app(reconnect_t *app)
{
    if (conn_status == TLS_CONNECTED_STATUS) {
        if (app_session.status == APPLICATION_SESSION_INACTIVE
                && reconnect_ready(app)) {
            /* asynchronous reconnect */
            if (start_application_layer_session() == ESP_OK) {
                reconnect_reset(app);
            } else {
                reconnect_failure(app);
                if (reconnect_exhausted(app)) {
                    process_application_session_lost();
                }
            }
        }
    }
}

/* Initialises and starts a new DNS service session */
static esp_err_t start_dns_service(void)
{
    uint8_t mac[6];
    char hostname[32];
    char instance[32];
    esp_err_t err;

    if (dns_session.started) 
        return ESP_OK;

    err = esp_read_mac(mac, ESP_MAC_WIFI_STA);
    if (err != ESP_OK)
        return err;

    /* Hostname */
    snprintf(hostname, sizeof(hostname), "probe-%02X%02X%02X",
         mac[3], mac[4], mac[5]);

    /* Instance name derived from MAC address */
    snprintf(instance, sizeof(instance), "Anchor-%02X%02X%02X",
         mac[3], mac[4], mac[5]);

    err = mdns_init();
    if (err != ESP_OK) 
        return err;

    /* It should be marked as started here to be able to 
     * clear the resources in case of failure
     * */
    dns_session.started = true;
    
    err = mdns_hostname_set(hostname);
    if (err != ESP_OK) {
        shutdown_dns_service();
        return err;
    }

    err = mdns_instance_name_set(instance);
    if (err != ESP_OK) {
        shutdown_dns_service();
        return err;
    }

    err = mdns_service_add(NULL, "_anchor", "_tcp", TCP_PORT, NULL, 0);
    if (err != ESP_OK) {
        shutdown_dns_service();
        return err;
    }

    return ESP_OK;
}

/* Restarts DNS service session */
static esp_err_t restart_dns_service(void)
{
    shutdown_dns_service();
    return start_dns_service();
}

/* Invalidates the DNS service session and cleans up resources */
static void shutdown_dns_service(void)
{
    if (!dns_session.started)
        return;
    dns_session.started = false;
    mdns_free();
}

/* Tries to obtain resolved endpoints */
static esp_err_t try_resolve_dns(void)
{
    mdns_result_t *results = NULL;

    esp_err_t err = do_dns_query(&results);

    if (err == ESP_ERR_INVALID_STATE) {
        err = restart_dns_service();

        if (err != ESP_OK) {
            return err;
        }

        err = do_dns_query(&results);
    }

    if (err != ESP_OK) {
        return err;
    }

    if (!results) {
        return ESP_ERR_NOT_FOUND;
    }

    err = select_dns_host(results);
    mdns_query_results_free(results);
    return err;
}

/* Filters out inappropriate resolution results.
 * Initialises the TLS session on success.
 * */
static esp_err_t select_dns_host(mdns_result_t *results) 
{
    while (results != NULL) {
        if (good_host(results)) {
            tls_session.ep.port = results->port;
            tls_session.ep.valid = true;
            return ESP_OK;
        }

        results = results->next;
    }

    return ESP_ERR_NOT_FOUND;
}

/* Perform DNS resolution */
static esp_err_t do_dns_query(mdns_result_t **results)
{
    return mdns_query_ptr("_rwfapd_station", "_tcp", 3000,
            MAX_DNS_RECORDS_TO_QUERY, results);
}

/* Criterion of accepting a resolved host. 
 * At the moment, it's as simple as a basic sanity check 
 * */
static bool good_host(mdns_result_t *r)
{
    /* According to IDF 6.0 documentation, hostname 
     * does not contain a ".local" postfix
     * */
    return (r->port != 0 && r->hostname != NULL &&
            strcmp(r->hostname, "_rwfapd_station") == 0);
}

/* Main TLS session logic */
static void run_tls_session(void)
{
    switch (tls_session.io_op_pending) {
        case TLS_IO_READ_PENDING:
            do_tls_rx();
            return;

        case TLS_IO_WRITE_PENDING:
            do_tls_tx();
            return;

        case TLS_IO_NONE_PENDING:
        default:
            break;
    }

    do_tls_rx();

    /* Only attempt TX if RX did not suspend a TLS operation. */
    if (tls_session.io_op_pending == TLS_IO_NONE_PENDING) {
        do_tls_tx();
    }
}

/* Handles receiving packets */
static void do_tls_rx(void)
{
    if (tls_session.status != TLS_SESSION_ACTIVE) {
        return;
    }

    switch(check_tls_socket_ready(tls_session.rx_state.wait)) {
        case TLS_SOCKET_NOT_READY: 
            return;
        case TLS_SOCKET_ERROR:
            process_tls_disconnect();
            return;
        default:
            break;
    }

    raw_network_data_t packet;
    for (int i = 0; i < MAX_TLS_RX_PACKETS_PER_ITERATION; ++i) {

        ssize_t ret = esp_tls_conn_read(
            tls_session.tls,
            packet.data,
            sizeof(packet.data)
        );

        if (ret > 0) {
            tls_session.rx_state.wait = TLS_IO_WAIT_NONE;
            tls_session.io_op_pending = TLS_IO_NONE_PENDING;

            if (process_rx_bytes(packet.data, ret) != ESP_OK) {
                /* Invalid framing or application protocol error */
                process_tls_disconnect();
                return;
            }
            continue;
        }

        if (ret == ESP_TLS_ERR_SSL_WANT_READ) {
            tls_session.rx_state.wait = TLS_IO_WAIT_READ;
            tls_session.io_op_pending = TLS_IO_READ_PENDING;
            return;
        }

        if (ret == ESP_TLS_ERR_SSL_WANT_WRITE) {
            tls_session.rx_state.wait = TLS_IO_WAIT_WRITE;
            tls_session.io_op_pending = TLS_IO_READ_PENDING;
            return;
        }

        process_tls_disconnect();
        return;
    }
}

static esp_err_t process_rx_bytes(const uint8_t *data, size_t len)
{
    /* Packets are expected both during ACTIVE and CONNECTING
     * states 
     * */
    // if (app_session.status != APPLICATION_SESSION_INACTIVE) {
    tls_rx_stream_t *s = &tls_session.rx_stream;

    if (data == NULL || len > sizeof(s->data) - s->used) {
        return ESP_ERR_INVALID_SIZE;
    }

    memcpy(s->data + s->used, data, len);
    s->used += len;

    while (s->used >= APPLICATION_FRAME_HEADER_SIZE) {
        uint32_t frame_len = decode_frame_length(s->data);

        if (frame_len == 0 || frame_len > APPLICATION_MAX_FRAME_SIZE) {
            return ESP_ERR_INVALID_SIZE;
        }

        size_t total = APPLICATION_FRAME_HEADER_SIZE + (size_t)frame_len;

        if (s->used < total) {
            break;  
        }

        raw_network_data_t packet;
        packet.len = (int)frame_len;
        memcpy(packet.data, s->data + APPLICATION_FRAME_HEADER_SIZE,
               frame_len);

        esp_err_t err = application_process_rx_packets(&packet);
        if (err != ESP_OK) {
            return err;
        }

        s->used -= total;
        memmove(s->data, s->data + total, s->used);
    }

    return ESP_OK;
}

/* Handles sending packets */
static void do_tls_tx(void)
{
    if (tls_session.status != TLS_SESSION_ACTIVE) {
        return;
    }

    switch(check_tls_socket_ready(tls_session.tx_state.wait)) {
        case TLS_SOCKET_NOT_READY: 
            return;
        case TLS_SOCKET_ERROR:
            process_tls_disconnect();
            return;
        default:
            break;
    }

    for (int i = 0; i < MAX_TLS_TX_PACKETS_PER_ITERATION; ++i) {

        if (!tls_session.tx_state.pending) {
            if (application_process_tx_packets(&tls_session.tx_state.packet) != ESP_OK)
                return;

            tls_session.tx_state.offset = 0;

            if (!good_tls_tx_packet()) {
                process_tls_disconnect();
                return;
            }

            tls_session.tx_state.pending = true;
        }

        ssize_t n = esp_tls_conn_write(
            tls_session.tls,
            tls_session.tx_state.packet.data + tls_session.tx_state.offset,
            tls_session.tx_state.packet.len - tls_session.tx_state.offset
        );

        if (n > 0) {
            tls_session.tx_state.wait = TLS_IO_WAIT_NONE;
            tls_session.io_op_pending = TLS_IO_NONE_PENDING;
            tls_session.tx_state.offset += n;

            if (tls_session.tx_state.offset == tls_session.tx_state.packet.len) {
                tls_session.tx_state.pending = false;
            }

            continue;
        }

        if (n == 0)
            return;

        if (n == ESP_TLS_ERR_SSL_WANT_READ) {
            tls_session.tx_state.wait = TLS_IO_WAIT_READ;
            tls_session.io_op_pending = TLS_IO_WRITE_PENDING;
            return;
        }

        if (n == ESP_TLS_ERR_SSL_WANT_WRITE) {
            tls_session.tx_state.wait = TLS_IO_WAIT_WRITE;
            tls_session.io_op_pending = TLS_IO_WRITE_PENDING;
            return;
        }

        process_tls_disconnect();
        return;
    }
}

/* Handles the time when tls session is being established 
 * asynchronously 
 * */
static void run_tls_session_connecting(void)
{
    switch (check_tls_connect()) {
        case TLS_CONNECT_ESTABLISHED:
            tls_session.status = TLS_SESSION_ACTIVE;
            process_tls_connect();
            break;

        case TLS_CONNECT_PENDING:
            if (tls_connect_timed_out())
                process_tls_disconnect();
            break;

        case TLS_CONNECT_FAILED:
            process_tls_disconnect();
            break;
    }
}

/* Check the state of asynchronously connect TLS session */
static tls_connect_check_t check_tls_connect(void)
{
    if (tls_session.tls == NULL ||
        tls_session.status != TLS_SESSION_CONNECTING) {
        return TLS_CONNECT_FAILED;
    }

    int ret = esp_tls_conn_new_async(
        tls_session.hostname,
        strlen(tls_session.hostname),
        tls_session.ep.port,
        &tls_cfg,
        tls_session.tls
    );

    if (ret == 1) {
        return TLS_CONNECT_ESTABLISHED;
    }

    if (ret == 0) {
        return TLS_CONNECT_PENDING;
    }

    return TLS_CONNECT_FAILED;
}

/* Checks if TLS socket is ready for asynchronous reads/writes 
 * to deal with network IO more efficiently
 * */
static tls_socket_ready_t check_tls_socket_ready(tls_io_wait_t wait)
{
    if (wait == TLS_IO_WAIT_NONE) {
        return TLS_SOCKET_READY;
    }

    int sockfd = -1;
    if (esp_tls_get_conn_sockfd(tls_session.tls, &sockfd) != ESP_OK ||
        sockfd < 0) {
        return TLS_SOCKET_ERROR;
    }

    fd_set readfds;
    fd_set writefds;
    FD_ZERO(&readfds);
    FD_ZERO(&writefds);

    if (wait == TLS_IO_WAIT_READ) {
        FD_SET(sockfd, &readfds);
    } else {
        FD_SET(sockfd, &writefds);
    }

    struct timeval tv = {
        .tv_sec = 0,
        .tv_usec = 0
    };

    int ret = select(sockfd + 1, &readfds, &writefds, NULL, &tv);

    if (ret < 0) {
        if (errno == EINTR) {
            return TLS_SOCKET_NOT_READY;
        }
        return TLS_SOCKET_ERROR;
    }

    return ret > 0 ? TLS_SOCKET_READY : TLS_SOCKET_NOT_READY;
}

 /* Checks if TLS timeout hasn't been exceeded */
static bool tls_connect_timed_out(void)
{
    return (int32_t)(xTaskGetTickCount()
                            - tls_session.connecting_deadline) >= 0;
}

/* TLS TX packet sanity check */
static bool good_tls_tx_packet(void)
{
    return tls_session.tx_state.packet.len > 0
            && tls_session.tx_state.offset >= 0
            && tls_session.tx_state.offset <=
                tls_session.tx_state.packet.len
            && tls_session.tx_state.packet.len <=
                sizeof(tls_session.tx_state.packet.data);
}

/* Starts a TLS session asynchronously */
static esp_err_t start_tls_session(void)
{
    if (tls_session.status != TLS_SESSION_INACTIVE ||
        !tls_session.ep.valid) {
        return ESP_ERR_INVALID_STATE;
    }

    tls_cfg.non_block = true;

    esp_tls_t *tls = esp_tls_init();
    if (tls == NULL) {
        return ESP_ERR_NO_MEM;
    }

    tls_session.tls = tls;
    tls_session.status = TLS_SESSION_CONNECTING;

    int ret = esp_tls_conn_new_async(
        tls_session.hostname,
        strlen(tls_session.hostname),
        tls_session.ep.port,
        &tls_cfg,
        tls
    );

    if (ret == 1) {
        /* Immidiate connection */
        tls_session.status = TLS_SESSION_ACTIVE;
        process_tls_connect();
        /* TLS turned off while processing TLS connect event */
        if (conn_status != TLS_CONNECTED_STATUS)
            return ESP_FAIL;
    } else if (ret < 0) {
        /* Failure to connect */
        shutdown_tls_session();
        return ESP_FAIL;
    }
    /* Waiting */
    tls_session.connecting_deadline =
        xTaskGetTickCount() +
        pdMS_TO_TICKS(MAX_TLS_CONNECT_TIMEOUT_MS);

    return ESP_OK;
}

/* A clean TLS session shutdown */
static void shutdown_tls_session(void)
{
    if (tls_session.tls != NULL) {
        esp_tls_conn_destroy(tls_session.tls);
        tls_session.tls = NULL;
    }

    tls_session.status = TLS_SESSION_INACTIVE;
    tls_session.rx_state.wait = TLS_IO_WAIT_NONE;
    tls_session.tx_state.wait = TLS_IO_WAIT_NONE;
    tls_session.io_op_pending = TLS_IO_NONE_PENDING;
    tls_session.tx_state.pending = false;
    tls_session.tx_state.offset = 0;
    tls_session.rx_stream.used = 0;
}

/* Initialise and start application layer session */
static esp_err_t start_application_layer_session(void)
{
    esp_err_t err = application_init();
    if (err == ESP_OK) {
        app_session.status = APPLICATION_SESSION_CONNECTING;
    } 

    return err;
}

static esp_err_t restart_application_layer_session(void)
{
    shutdown_application_layer_session();
    return start_application_layer_session();
}

/* Shut down application layer session */
static void shutdown_application_layer_session(void)
{
    app_session.status = APPLICATION_SESSION_INACTIVE;
    application_deinit();
}

/* Main event dispatcher */
static void dispatch_events(conn_evt_t evt)
{
    switch (evt) {
        case CONN_EVT_WIFI_CONNECTED:
            process_wifi_connect();
            break;

        case CONN_EVT_WIFI_DISCONNECTED:
            process_wifi_disconnect();
            break;

        case CONN_EVT_GOT_IP:
            process_got_ip();
            break;

        case CONN_EVT_APPLICATION_SESSION_CONNECTED:
            process_application_session_connect();
            break;

        case CONN_EVT_APPLICATION_SESSION_AUTH_FAILED:
            process_application_session_auth_failed();
            break;

        case CONN_EVT_APPLICATION_SESSION_DISCONNECTED:
            process_application_session_disconnect();
            break;
    }
}

/* WiFi connection established */
static void process_wifi_connect(void) 
{
    if (conn_status != WIFI_CONNECTING_STATUS)
        return;

    conn_status = WIFI_CONNECTED_STATUS;
    reconnect_reset(&conn_reconnect.wifi);
}

/* If WiFi fails, shut down all session above in the stack 
 * and try to reconnect.
 * */
static void process_wifi_disconnect(void)
{
    switch (conn_status) {
        case APPLICATION_LAYER_CONNECTED_STATUS:
            shutdown_application_layer_session();
            /* fallthrough */
        case TLS_CONNECTED_STATUS:
            /* fallthrough */
        case TLS_CONNECTING_STATUS:
            shutdown_tls_session();
            shutdown_dns_service();
            /* fallthrough */
        case WIFI_CONNECTED_STATUS:
            conn_status = WIFI_CONNECTING_STATUS;
            /* fallthrough */
        case WIFI_CONNECTING_STATUS:
            reconnect_start(&conn_reconnect.wifi);
            /* fallthrough */
        case WAITING_FOR_WIFI_CREDS_STATUS:
            break;
    }
}

/* WiFi reconnection attempts have crossed the limit
 * */
static void process_wifi_lost(void)
{
    conn_status = WAITING_FOR_WIFI_CREDS_STATUS;
    wifi_clean_connect();
    reconnect_reset(&conn_reconnect.wifi);
}

/* A received IP is good sign that the network is ready for TLS */
static void process_got_ip(void)
{
    if (conn_status == WIFI_CONNECTED_STATUS) {
        conn_status = TLS_CONNECTING_STATUS;
        reconnect_start(&conn_reconnect.dns);
    }
}

/* TLS succeeds */
static void process_tls_connect(void) 
{
    if (conn_status != TLS_CONNECTING_STATUS)
        return; 

    conn_status = TLS_CONNECTED_STATUS;
    reconnect_reset(&conn_reconnect.tls);

    if (start_application_layer_session() != ESP_OK) 
        process_tls_disconnect();
}

/* If TLS fails, shut down all session above in the stack 
 * and try to reconnect.
 * */
static void process_tls_disconnect(void)
{
    switch (conn_status) {
        case APPLICATION_LAYER_CONNECTED_STATUS:
            shutdown_application_layer_session();
            /* fallthrough */
        case TLS_CONNECTED_STATUS:
            conn_status = TLS_CONNECTING_STATUS;
            /* fallthrough */
        case TLS_CONNECTING_STATUS:
            shutdown_tls_session();
            if (!reconnect_active(&conn_reconnect.tls))
                reconnect_start(&conn_reconnect.tls);
            /* fallthrough */
        default:
            break;
    }
}

/* TLS reconnection attempts have crossed the limit.
 * The session is invalidated and endpoint must be resolved again.
 * */
static void process_tls_lost(void)
{
    tls_session.ep.valid = false;
    reconnect_reset(&conn_reconnect.tls);
    reconnect_start(&conn_reconnect.dns);
}

/* Application layer session established */
static void process_application_session_connect(void)
{
    if (app_session.status != APPLICATION_SESSION_CONNECTING)
        return;

    app_session.status = APPLICATION_SESSION_ACTIVE;
    conn_status = APPLICATION_LAYER_CONNECTED_STATUS;
    reconnect_reset(&conn_reconnect.app);
}

/* Application layer handshake failed. Retry it */
static void process_application_session_auth_failed(void)
{
    if (app_session.status != APPLICATION_SESSION_CONNECTING)
        return;

    if (restart_application_layer_session() != ESP_OK)
        process_tls_disconnect();
}

/* Application layer session ended. It must be invalidated 
 * and reestablished 
 * */
static void process_application_session_disconnect(void)
{
    if (app_session.status != APPLICATION_SESSION_ACTIVE)
        return;

    shutdown_application_layer_session();
    conn_status = TLS_CONNECTED_STATUS;
    if (!reconnect_active(&conn_reconnect.app))
        reconnect_start(&conn_reconnect.app);
}

/* Application layer session reconnection attempts have crossed
 * the limit. The session is invalidated.
 * */
static void process_application_session_lost(void)
{
    reconnect_reset(&conn_reconnect.app);
    process_tls_disconnect();
}
