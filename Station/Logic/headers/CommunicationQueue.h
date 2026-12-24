#ifndef COMMUNICATION_QUEUE_H
#define COMMUNICATION_QUEUE_H

#include "ConsumerWakeup.h"
#include <deque>
#include <optional>

template<typename Data, size_t Cap = 4096>
class CommunicationQueue {
public:
    explicit CommunicationQueue(ConsumerWakeup* wakeup = nullptr)
    : p_wakeup(wakeup)
    , m_stopped{false}
    {}

    bool push(Data data) {
        {
            std::lock_guard lock(m_mutex);

            if (m_stopped || m_queue.size() >= Cap)
                return false;

            m_queue.push_back(std::move(data));
        }

        m_cv.notify_one();

        if (p_wakeup)
            p_wakeup->notify();

        return true;
    }

    std::optional<Data> waitPop(std::stop_token stop = {}) {
        std::unique_lock lock(m_mutex);

        m_cv.wait(lock, stop, [this] {
            return !m_queue.empty() || m_stopped;
        });

        if (stop.stop_requested() || m_queue.empty())
            return std::nullopt;

        auto result = std::move(m_queue.front());
        m_queue.pop_front();

        return result;
    }

    std::optional<Data> tryPop() {
        std::lock_guard lock(m_mutex);

        if (m_queue.empty()) return std::nullopt;

        auto out = std::optional<Data>{std::move(m_queue.front())};
        m_queue.pop_front();
        
        return out;
    }

    void stop() noexcept {
        {
            std::lock_guard lock(m_mutex);
            m_stopped = true;
        }

        m_cv.notify_all();

        if (p_wakeup)
            p_wakeup->notify();
    }

    size_t size() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_queue.size();
    }

    ConsumerWakeup* getWakeup() const noexcept {
        return p_wakeup;
    }

private:
    ConsumerWakeup* p_wakeup;
    
    mutable std::mutex m_mutex;
    std::condition_variable_any m_cv;

    std::deque<Data> m_queue;

    bool m_stopped;
};

template <typename Queue, typename Handler>
bool processQueue(Queue& queue, Handler&& handler, size_t limit) {
    bool processed = false;

    while (limit-- > 0) {
        auto message = queue.tryPop();

        if (!message)
            break;

        handler(*message);
        processed = true;
    }

    return processed;
}

#endif // !COMMUNICATION_QUEUE_H
