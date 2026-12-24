#ifndef WORKER_H
#define WORKER_H

#include <thread>

// TODO maybe replace with inheritance and is_base_of_v<>
template<typename C>
concept Consumer = requires(C& c, std::stop_token stop) {
    { c.consume(stop) } -> std::same_as<void>;
};

template<typename Engine, Consumer InputConsumer, typename OutputQueue, typename... InputQueues>
class Worker {
public:
    Worker(OutputQueue& output, InputQueues&... input)
    : m_engine(output)
    , m_consumer(input..., std::ref(m_engine))
    {}

    ~Worker() {
        stop();
    }

    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    void start() {
        if (m_thread.joinable())
            if (m_thread.get_stop_token().stop_requested())
                return;

        m_thread = std::jthread([this](std::stop_token stop){
            run(stop);
        });
    }

    void stop() {
        if (m_thread.joinable()) {
            m_thread.request_stop();
            m_thread.join();
        }
    }

private:
    void run(std::stop_token stop) {
        m_consumer.consume(stop);
    }

    Engine m_engine;
    InputConsumer m_consumer;

    std::jthread m_thread;
};

#endif
