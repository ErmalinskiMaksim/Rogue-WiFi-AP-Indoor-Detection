#include "nvs_flash.h"
#include "wifi_radar.h"
#include "application_layer.h"
#include "conn_coordinator.h"

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    if (wifi_server_init() != ESP_OK) {
        return;
    }

    if (conn_init() != ESP_OK) {
        return;
    }
}
