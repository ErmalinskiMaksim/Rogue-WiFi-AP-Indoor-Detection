/* This module is responsible for handling the stage when the 
 * anchors are not connected to a Wi-Fi network.
 * It occurs either in the very beginning of execution flow or
 * in case the connection is fully lost and reconnection is 
 * necessary.
 */

#include "ble_manager.h"
#include "conn_coordinator.h"

/* BLE includes */
#include "host/ble_hs.h"
#include "host/ble_hs_mbuf.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"

/* NimBLE includes */
#include "nimble/ble.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

/* GAP includes */
#include "host/ble_gap.h"
#include "services/gap_ble_svc_gap.h"

/* GATT includes */
#include "host/ble_att.h"
#include "host/ble_gatt.h"
#include "services/gatt/ble_svc_gatt.h"
#include "freertos/idf_additions.h"

#define TAG "NimBLE_GATT_Server"
#define DEVICE_NAME "ANCHOR"
#define BLE_GAP_APPEARANCE_GENERIC_TAG 0x0200
#define BLE_GAP_URI_PREFIX_HTTPS 0x17
#define BLE_GAP_LE_ROLE_PERIPHERAL 0x00

#define CMD_TYPE_PROVISIONING   0x01u

extern QueueHandle_t conn_provisioning_queue;

/* NimBLE callbacks */
static void on_stack_reset(int reason);
static void on_stack_sync(void);

/* GAP */
static void adv_init(void);
static void gap_init(void);
static void gap_start_advertising(void);
static int gap_event_handler(struct ble_gap_event *event, void *arg);
static uint8_t own_addr_type;
static uint8_t addr_val[6] = {0};

/* GATT */
static void gatt_svr_disconnect_cb(void);
static bool gatt_svr_is_disconnected(void);
static void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg);
static void gatt_svr_subscribe_cb(struct ble_gap_event *event);
static int gatt_svc_init(void);

/* GATT characteristics */
static int provisioning_chr_access(uint16_t conn_handle, uint16_t attr_handle,
                          struct ble_gatt_access_ctxt *ctxt, void *arg);

/* UUIDs */
static const ble_uuid128_t wifi_ap_scanner_svc_uuid = BLE_UUID128_INIT(0xd6, 0x8c, 0xcc, 0xb9, 0x43, 0xa4, 0x45, 0x20, 0xa9, 0x5c, 0xd6, 0xef, 0x05, 0x9d, 0x4b, 0xae);
static const ble_uuid128_t provisioning_chr_uuid = BLE_UUID128_INIT(0xd3, 0x01, 0xcb, 0xa7, 0x8d, 0x3c, 0x44, 0xd4, 0x9d, 0xbd, 0xc1, 0x21, 0x72, 0x32, 0x12, 0x6b);

/* characteristic handles */
static uint16_t provisioning_chr_val_handle;

/* BLE connection handle */
static uint16_t ble_conn_handle - BLE_HS_CONN_HANDLE_NONE;

/* notify flags */
static bool provisioning_notify_enabled = false;

/* GATT services table */
static const struct ble_gatt_svc_def gatt_svr_svcs[] = {
    /* Wifi */
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &provisioning_svc_uuid.u,
        .characteristics =
            (struct ble_gatt_chr_def[]){ /* wifi scanner */
                                        {.uuid = &provisioning_chr_uuid.u,
                                         .access_cb = provisioning_chr_access,
                                         .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC,
                                         .val_handle = &provisioning_chr_val_handle 
                                        }, 
                                        {0}},
    }, {0,},
};

/* Called when BLE stack resets due to errors */
static void on_stack_reset(int reason)
{
    ESP_LOGI(TAG, "nimble stack reset, reset reason: %d", reason);
}

/* Called when host synchronizes with controller */
static void on_stack_sync(void) 
{
    adv_init();
}

/* BLE configuration */
void nimble_host_config_init(void)
{
    /* Host callbacks */
    ble_hs_cfg.reset_cb = ble_on_stack_reset;
    ble_hs_cfg.sync_cb = ble_on_stack_sync;
    ble_hs_cfg.gatts_register_cb = ble_gatt_svr_register_cb;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.= ble_gatt_svr_register_cb;

    /* Link encryption */
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    // TODO ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;

    ble_store_config_init();
}

void nimble_host_task(void *param)
{
    ESP_LOGI(TAG, "nimble host has been started!");

    nimble_port_run();

    vTaskDelete(NULL);
}

static void start_advertising(void)
{
    int rc = 0;
    const char *name;
    struct ble_hs_adv_fields adv_fields = {0};
    struct ble_hs_adv_fields rsp_fields = {0};
    struct ble_gap_adv_params adv_params = {0};

    /* Set advertising flags */
    adv_fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    /* Set device name */
    name = ble_svc_gap_device_name();
    adv_fields.name = (uint8_t *)name;
    adv_fields.name_len = strlen(name);
    adv_fields.name_is_complete = 1;

    /* Set device tx power */
    adv_fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;
    adv_fields.tx_pwr_lvl_is_present = 1;

    /* Set device appearance */
    adv_fields.appearance = BLE_GAP_APPEARANCE_GENERIC_TAG;
    adv_fields.appearance_is_present = 1;

    /* Set device LE role */
    adv_fields.le_role = BLE_GAP_LE_ROLE_PERIPHERAL;
    adv_fields.le_role_is_present = 1;

    /* Set advertiement fields */
    rc = ble_gap_adv_set_fields(&adv_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set advertising data, error code: %d", rc);
        return;
    }

    /* Set device address */
    rsp_fields.device_addr = addr_val;
    rsp_fields.device_addr_type = own_addr_type;
    rsp_fields.device_addr_is_present = 1;

    /* Set advertising interval */
    rsp_fields.adv_itvl = BLE_GAP_ADV_ITVL_MS(500);
    rsp_fields.adv_itvl_is_present = 1;

    /* Set scan response fields */
    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set scan response data, error code: %d", rc);
        return;
    }

    /* Set non-connetable and general discoverable mode to be a beacon */
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    /* Set advertising interval */
    adv_params.itvl_min = BLE_GAP_ADV_ITVL_MS(500);
    adv_params.itvl_max = BLE_GAP_ADV_ITVL_MS(510);

    /* Start advertising */
    rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &adv_params,
                           gap_event_handler, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to start advertising, error code: %d", rc);
        return;
    }
    ESP_LOGI(TAG, "advertising started!");
}

/*
 * NimBLE applies an event-driven model to keep GAP service going
 * ble_gap_event_handler is a callback function registered when 
 * calling ble_gap_adv_start API and called when a GAP event arrives
 */
static int gap_event_handler(struct ble_gap_event *event, void *arg)
{
    int rc = 0;
    struct ble_gap_conn_desc desc;

    /* Handle different GAP event */
    switch (event->type) {

    /* Connect event */
    case BLE_GAP_EVENT_CONNECT:
        /* A new connection was established or a connection attempt failed. */
        ESP_LOGI(TAG, "connection %s; status=%d",
                 event->connect.status == 0 ? "established" : "failed",
                 event->connect.status);

        /* Connection succeeded */
        if (event->connect.status == 0) {
            /* Check connection handle */
            rc = ble_gap_conn_find(event->connect.conn_handle, &desc);
            if (rc != 0) {
                ESP_LOGE(TAG,
                         "failed to find connection by handle, error code: %d",
                         rc);
                return rc;
            }

            /* Try to update connection parameters */
            struct ble_gap_upd_params params = {.itvl_min = desc.conn_itvl,
                                                .itvl_max = desc.conn_itvl,
                                                .latency = 3,
                                                .supervision_timeout =
                                                    desc.supervision_timeout};
            rc = ble_gap_update_params(event->connect.conn_handle, &params);
            if (rc != 0) {
                ESP_LOGE(
                    TAG,
                    "failed to update connection parameters, error code: %d",
                    rc);
                return rc;
            }
        }
        /* Connection failed, restart advertising */
        else {
            start_advertising();
        }
        return rc;

    /* Disconnect event */
    case BLE_GAP_EVENT_DISCONNECT:
        /* A connection was terminated, print connection descriptor */
        ESP_LOGI(TAG, "disconnected from peer; reason=%d",
                 event->disconnect.reason);
        gatt_svr_disconnect_cb();
        // TODO ble_store_util_delete_peer(&event->disconnect.conn.peer_addr);
        /* Restart advertising */
        start_advertising();
        return rc;

    /* Encryption event */
    case BLE_GAP_EVENT_ENC_CHANGE:
        if (event->enc_change.status == 0) {
            ESP_LOGI(TAG, "Link encrypted");
        }
        break;

    /* Connection parameters update event */
    case BLE_GAP_EVENT_CONN_UPDATE:
        /* The central has updated the connection parameters. */
        ESP_LOGI(TAG, "connection updated; status=%d",
                 event->conn_update.status);

        /* Print connection descriptor */
        rc = ble_gap_conn_find(event->conn_update.conn_handle, &desc);
        if (rc != 0) {
            ESP_LOGE(TAG, "failed to find connection by handle, error code: %d",
                     rc);
            return rc;
        }
        return rc;

    /* Advertising complete event */
    case BLE_GAP_EVENT_ADV_COMPLETE:
        /* Advertising completed, restart advertising */
        ESP_LOGI(TAG, "advertise complete; reason=%d",
                 event->adv_complete.reason);
        start_advertising();
        return rc;

    /* Notification sent event */
    case BLE_GAP_EVENT_NOTIFY_TX:
        if ((event->notify_tx.status != 0) &&
            (event->notify_tx.status != BLE_HS_EDONE)) {
            /* Print notification info on error */
            ESP_LOGI(TAG,
                     "notify event; conn_handle=%d attr_handle=%d "
                     "status=%d is_indication=%d",
                     event->notify_tx.conn_handle, event->notify_tx.attr_handle,
                     event->notify_tx.status, event->notify_tx.indication);
        }
        return rc;

    /* Subscribe event */
    case BLE_GAP_EVENT_SUBSCRIBE:
        /* Print subscription info to log */
        ESP_LOGI(TAG,
                 "subscribe event; conn_handle=%d attr_handle=%d "
                 "reason=%d prevn=%d curn=%d previ=%d curi=%d",
                 event->subscribe.conn_handle, event->subscribe.attr_handle,
                 event->subscribe.reason, event->subscribe.prev_notify,
                 event->subscribe.cur_notify, event->subscribe.prev_indicate,
                 event->subscribe.cur_indicate);

        /* GATT subscribe event callback */
        gatt_svr_subscribe_cb(event);
        return rc;

    // case BLE_GAP_EVENT_REPEAT_PAIRING:
    //     ESP_LOGI(TAG, "Repeat pairing detected, deleting old bond");
    //     ble_store_util_delete_peer(&event->repeat_pairing.peer_addr);
    //     return BLE_GAP_REPEAT_PAIRING_RETRY;

    /* MTU update event */
    case BLE_GAP_EVENT_MTU:
        /* Print MTU update info to log */
        ESP_LOGI(TAG, "mtu update event; conn_handle=%d cid=%d mtu=%d",
                 event->mtu.conn_handle, event->mtu.channel_id,
                 event->mtu.value);
        return rc;
    }

    return rc;
}

static void adv_init(void)
{
    int rc = 0;

    rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) {
        ESP_LOGE(TAG, "device does not have any available bt address!");
        return;
    }

    rc = ble_hs_id_infer_auto(0, &own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to infer address type, error code: %d", rc);
        return;
    }

    rc = ble_hs_id_copy_addr(own_addr_type, addr_val, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to copy device address, error code: %d", rc);
        return;
    }

    /* Start advertising. */
    start_advertising();
}

static int gap_init(void)
{
    int rc = 0;

    /* Call NimBLE GAP initialization API */
    ble_svc_gap_init();

    /* Set GAP device name */
    rc = ble_svc_gap_device_name_set(DEVICE_NAME);
    if (rc != 0) {
        ESP_LOGE(TAG, "failed to set device name to %s, error code: %d",
                 DEVICE_NAME, rc);
        return rc;
    }
    return rc;
}


static int provisioning_chr_access (uint16_t conn_handle, 
                                    uint16_t attr_handle,
                                    struct ble_gatt_access_ctxt *ctxt,
                                    void *arg)
{
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
        return BLE_ATT_ERR_UNLIKELY;

    /* Check if the link is encrypted */
    struct ble_gap_conn_desc desc;
    int rc = ble_gap_conn_find(conn_handle, &desc);
    if (rc || !desc.sec_state.encrypted)
        return BLE_ATT_ERR_INSUFFICIENT_ENC;

    const uint8_t *data = ctxt->om->om_data;
    int len = ctxt->om->om_len;

    /* Data format: 
     * [cmd_type:1][cmd:1][ssid_len:1][ssid:1-32][pass_len:1][pass:1-64] 
     * */
    int min_len = 4; /* counts only constant length fields */
    if (len < min_len) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    if (data[0] != CMD_TYPE_PROVISIONING) 
        return BLE_ATT_ERR_UNLIKELY;

    uint8_t cmd = data[1];
    conn_cmd_t msg = {0};
    uint8_t offset = 2;
    switch(cmd) {
        case CMD_CONN_WIFI_CONNECT:
            /* SSID */ 
            msg.creds.ssid_len = data[offset++];
            min_len += msg.creds.ssid_len;
            if (len < min_len || msg.creds.ssid_len > 32) 
                return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
            memcpy(msg.creds.ssid, &data[offset], msg.creds.ssid_len);
            msg.creds.ssid[msg.creds.ssid_len] = '\0';
            offset += msg.creds.ssid_len;

            /* Password */
            msg.creds.pass_len = data[offset++];
            min_len += msg.creds.pass_len;
            if (len < min_len || msg.creds.pass_len > 64) 
                return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
            memcpy(msg.creds.pass, &data[offset], msg.creds.pass_len);
            msg.creds.pass[msg.creds.pass_len] = '\0';
            offset += msg.creds.pass_len;

            msg.cmd = cmd;
            if (xQueueSend(conn_provisioning_queue, &msg, 0) != pdTRUE)
                return BLE_ATT_ERR_UNLIKELY;

            break;
        default:
            return BLE_ATT_ERR_UNLIKELY;
    }

    return 0;
}

static void provisioning_notify_status(uint8_t status)
{
    if (!provisioning_notify_enabled || gatt_svr_is_disconnected())
        return;

    struct os_mbuf *om;
    om = ble_hs_mbuf_from_flat(&status, 1);
    if (!om) return;

    if (ble_gatts_notify_custom(ble_conn_handle,
                                provisioning_chr_val_handle,
                                om))
    {
        os_mbuf_free_chain(om);
    }

    /* Yield a bit to avoid congestion */
    vTaskDelay(pdMS_TO_TICKS(20));
}

/*
 *  Handle GATT attribute register events
 *      - Service register event
 *      - Characteristic register event
 *      - Descriptor register event
 */
static void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg)
{
    char buf[BLE_UUID_STR_LEN];

    /* Handle GATT attributes register events */
    switch (ctxt->op) {

    /* Service register event */
    case BLE_GATT_REGISTER_OP_SVC:
        ESP_LOGD(TAG, "registered service %s with handle=%d",
                 ble_uuid_to_str(ctxt->svc.svc_def->uuid, buf),
                 ctxt->svc.handle);
        break;

    /* Characteristic register event */
    case BLE_GATT_REGISTER_OP_CHR:
        ESP_LOGD(TAG,
                 "registering characteristic %s with "
                 "def_handle=%d val_handle=%d",
                 ble_uuid_to_str(ctxt->chr.chr_def->uuid, buf),
                 ctxt->chr.def_handle, ctxt->chr.val_handle);
        break;

    /* Descriptor register event */
    case BLE_GATT_REGISTER_OP_DSC:
        ESP_LOGD(TAG, "registering descriptor %s with handle=%d",
                 ble_uuid_to_str(ctxt->dsc.dsc_def->uuid, buf),
                 ctxt->dsc.handle);
        break;

    /* Unknown event */
    default:
        assert(0);
        break;
    }
}

/* GATT server subscribe event callback */
void gatt_svr_subscribe_cb(struct ble_gap_event *event) 
{
    if (event->subscribe.cur_notify) {
        ble_conn_handle = event->subscribe.conn_handle;
    }
    if (event->subscribe.attr_handle == wifi_scan_chr_val_handle) {
        provisioning_notify_enabled   = event->subscribe.cur_notify;
    } 
}

/* GATT server connection predicate */
static bool gatt_svr_is_disconnected()
{
    return ble_conn_handle == BLE_HS_CONN_HANDLE_NONE;
}

/*
 *  GATT server disconnect event callback
 *      1. Mark the connection handle invalid 
 *      2. Reset the notify flags
 */
static void gatt_svr_disconnect_cb(void)
{
    /* 1. Mark the connection handle invalid*/
    ble_conn_handle = BLE_HS_CONN_HANDLE_NONE;

    /* 2. Reset the notify flags */
    provisioning_notify_enabled = false;
}

/*
 *  GATT server initialization
 *      1. Initialize GATT service
 *      2. Update NimBLE host GATT services counter
 *      3. Add GATT services to server
 */
static int gatt_svc_init(void)
{
    int rc;

    /* 1. GATT service initialization */
    ble_svc_gatt_init();

    /* 2. Update GATT services counter */
    rc = ble_gatts_count_cfg(gatt_svr_svcs);
    if (rc != 0) {
        return rc;
    }

    /* 3. Add GATT services */
    rc = ble_gatts_add_svcs(gatt_svr_svcs);
    if (rc != 0) {
        return rc;
    }

    return 0;
}
