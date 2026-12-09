#include "common.h"
#include "reconnect_manager.h"


static uint32_t calculate_backoff_delay(const reconnect_t *r)
{
    if (r->attempts == 0) {
        return 0;
    }

    uint32_t multiplier = 1U << (r->attempts - 1);
    uint32_t delay = r->initial_delay_ms * multiplier;

    return MIN(delay, r->max_delay_ms);
}

void reconnect_init(reconnect_t *r, uint32_t initial_delay_ms,
                    uint32_t max_delay_ms, uint8_t max_attempts) 
{
    r->initial_delay_ms = MIN(initial_delay_ms, max_delay_ms);
    r->max_delay_ms = max_delay_ms;
    r->max_attempts = max_attempts;
    r->attempts = 0;
    r->active = false;
}

void reconnect_start(reconnect_t *r) 
{
    reconnect_reset(r);
    r->active = true;
    r->next_attempt = xTaskGetTickCount();
}

void reconnect_reset(reconnect_t *r)
{
    r->attempts = 0;
    r->active = false;
}

bool reconnect_ready(reconnect_t *r)
{
    return reconnect_active(r)
        && ((int32_t)(xTaskGetTickCount() - r->next_attempt) >= 0);
}

bool reconnect_exhausted(reconnect_t *r)
{
    return (r->attempts >= r->max_attempts);
}

bool reconnect_active(reconnect_t *r)
{
    return r->active;
}

void reconnect_failure(reconnect_t *r)
{
    if (!reconnect_active(r)) return;

    r->attempts++;
    if (reconnect_exhausted(r)) {
        r->active = false;
        return;
    }
    r->next_attempt = xTaskGetTickCount() 
                        + pdMS_TO_TICKS(calculate_backoff_delay(r));
}
