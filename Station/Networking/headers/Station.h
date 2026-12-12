#ifndef STATION_H
#define STATION_H

#include "Session.h"

class Station {
public:

    Station(asio::io_context& ioc, unsigned short port, Error ec);

    void start();

    void stop();

    bool isOpen() const noexcept;

    MeasurementQueue& measurements() noexcept;

private:

    void configTLS();
        
    void acceptNext();
private:

    asio::io_context& m_ioc;

    tcp::acceptor m_acceptor;

    ssl::context m_tlsContext;

    MeasurementQueue m_measurements;
};

#endif // !STATION_H
