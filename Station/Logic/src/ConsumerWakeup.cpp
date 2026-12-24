#include "ConsumerWakeup.h"

ConsumerWakeup::Generation ConsumerWakeup::generation() const noexcept {
    return m_generation.load(std::memory_order_acquire);
}

void ConsumerWakeup::notify() noexcept {
    m_generation.fetch_add(1, std::memory_order_release);
    m_cv.notify_one();
}

bool ConsumerWakeup::wait(Generation previous, std::stop_token stop) {
    std::unique_lock lock(m_mutex);

    return m_cv.wait(lock, stop, [&] {
        return generation() != previous;
    });
}
