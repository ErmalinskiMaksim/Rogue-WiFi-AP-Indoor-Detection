/* This module is resposible for managing the connection state.
 * It keeps track of whether the probe is connected to wi-fi
 * and whether TLS connection is still valid. When errors occur,
 * it tries to reconnect and return to a stable state
 */

#ifndef CONNECTION_COORDINATOR_H
#define CONNECTION_COORDINATOR_H

typedef struct {
    uint8_t ssid_len;
    uint8_t pass_len;
    char ssid[33];
    char pass[65];
} wifi_credentials_t;

/* External events */
typedef enum {
    CONN_EVT_WIFI_CONNECTED,
    CONN_EVT_WIFI_DISCONNECTED,
    CONN_EVT_GOT_IP,
    CONN_EVT_APPLICATION_SESSION_CONNECTED,
    CONN_EVT_APPLICATION_SESSION_AUTH_FAILED,
    CONN_EVT_APPLICATION_SESSION_DISCONNECTED
} conn_evt_t;

esp_err_t conn_init(void);
void conn_coordinate (void *param);
esp_err_t conn_send_evt(conn_evt_t evt);

#endif
