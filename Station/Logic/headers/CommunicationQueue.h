#ifndef COMMUNICATION_QUEUE_H
#define COMMUNICATION_QUEUE_H

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>

template<typename Data, size_t Cap = 4096>
class CommunicationQueue {
public:
    explicit CommunicationQueue()
    : m_stopped{false}
    {}

    bool push(Data data) noexcept {
        {
            std::lock_guard lock(m_mutex);

            if (m_queue.size() >= Cap)
                return false;

            m_queue.push_back(std::move(data));
        }

        m_cv.notify_one();
        return true;
    }

    std::optional<Data> pop() noexcept {
        std::unique_lock lock(m_mutex);

        m_cv.wait(lock, [this] {
            return !m_queue.empty() || m_stopped;
        });

        if (m_queue.empty() || m_stopped)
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
    }

    size_t size() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_queue.size();
    }

private:
    mutable std::mutex m_mutex;
    std::condition_variable m_cv;

    std::deque<Data> m_queue;

    bool m_stopped;
};

#endif // !COMMUNICATION_QUEUE_H
