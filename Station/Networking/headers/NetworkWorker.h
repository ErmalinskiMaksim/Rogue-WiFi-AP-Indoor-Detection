#ifndef NETWORK_WORKER_H
#define NETWORK_WORKER_H

#include "Station.h"
#include <thread>

class NetworkWorker {
public:
    NetworkWorker(unsigned short, MeasurementQueue&, AnchorConnectionQueue&);

    NetworkWorker(const NetworkWorker&) = delete;
    NetworkWorker& operator=(const NetworkWorker&) = delete;

    void start();
    void stop();

private:

    void requestStop();

private:
    asio::io_context m_ioc;
    asio::executor_work_guard<asio::io_context::executor_type>
        m_workGuard;
    asio::signal_set m_signals;

    Station m_station;

    std::jthread m_thread;
};

#endif
