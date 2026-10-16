#ifndef APPLICATION_LAYER_H
#define APPLICATION_LAYER_H

#define TX_BUFFER_SIZE 2048

typedef struct {
    int len;
    uint8_t data[TX_BUFFER_SIZE];
} raw_network_data_t;

esp_err_t application_init(void);
void application_deinit(void);
void application_poll(void);
esp_err_t application_process_rx_packets(raw_network_data_t *packet);
esp_err_t application_process_tx_packets(raw_network_data_t *packet);

#endif // APPLICATION_LAYER_H
