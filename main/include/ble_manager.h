#ifndef BLE_MANAGER_H
#define BLE_MANAGER_H

/* Library function */
void ble_store_config_init(void);

/* API */
void nimble_host_task (void *param);
void nimble_host_config_init (void);
void provisioning_notify_status (uint8_t status);

#endif // !BLE_MANAGER_H
