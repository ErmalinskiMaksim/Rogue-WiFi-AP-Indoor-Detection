#ifndef CONSUMER_WAKEUP_H
#define CONSUMER_WAKEUP_H

#include <atomic>
#include <condition_variable>

class ConsumerWakeup {
public:
    using Generation = uint64_t;

    Generation generation() const noexcept;

    void notify() noexcept;

    bool wait(Generation, std::stop_token);

private:
    std::atomic<Generation> m_generation{0};
    std::mutex m_mutex;
    std::condition_variable_any m_cv;
};

#endif
