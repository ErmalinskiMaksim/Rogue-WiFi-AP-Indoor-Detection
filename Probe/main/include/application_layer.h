#ifndef APPLICATION_LAYER_H
#define APPLICATION_LAYER_H

#define TX_BUFFER_SIZE          2048
#define APPLICATION_FRAME_HEADER_SIZE   4
#define APPLICATION_MAX_FRAME_SIZE      TX_BUFFER_SIZE

typedef struct {
    int len;
    uint8_t data[APPLICATION_FRAME_HEADER_SIZE + APPLICATION_MAX_FRAME_SIZE];
} raw_network_data_t;

esp_err_t application_init(void);
void application_deinit(void);
void application_poll(void);
esp_err_t application_process_rx_packets(raw_network_data_t *packet);
esp_err_t application_process_tx_packets(raw_network_data_t *packet);
uint32_t decode_frame_length(const uint8_t *src);

#endif // APPLICATION_LAYER_H
