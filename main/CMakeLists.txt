file(GLOB_RECURSE srcs "sources/*.c")

idf_component_register(INCLUDE_DIRS "include"
                       SRCS "${srcs}"
                       REQUIRES nvs_flash esp-tls esp_wifi esp_csi_gain_ctrl esp_timer)

target_add_binary_data(${COMPONENT_LIB} "certs/ca.crt" TEXT)
target_add_binary_data(${COMPONENT_LIB} "certs/anchor.crt" TEXT)
target_add_binary_data(${COMPONENT_LIB} "certs/anchor.key" TEXT)
target_add_binary_data(${COMPONENT_LIB} "wifi.creds" TEXT)
