#ifndef RECONNECT_MANAGER_H
#define RECONNECT_MANAGER_H

typedef struct {
    uint32_t initial_delay_ms;
    uint32_t max_delay_ms;
    uint8_t max_attempts;

    uint8_t attempts;
    TickType_t next_attempt;

    bool active;
} reconnect_t;


void reconnect_init(reconnect_t *r, uint32_t initial_delay_ms,
                    uint32_t max_delay_ms, uint8_t max_attempts);
void reconnect_start(reconnect_t *r);
void reconnect_reset(reconnect_t *r);
bool reconnect_ready(reconnect_t *r);
bool reconnect_exhausted(reconnect_t *r);
bool reconnect_active(reconnect_t *r);
void reconnect_failure(reconnect_t *r);

#endif // !RECONNECT_MANAGER_H
