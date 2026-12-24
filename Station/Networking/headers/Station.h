#ifndef STATION_H
#define STATION_H

#include "ApplicationSession.h"
#include "Session.h"

class Station {
public:

    Station(asio::io_context& ioc, unsigned short port, Error ec
            , MeasurementQueueView, AnchorConnectionQueueView);

    void start();

    void stop();

    bool isOpen() const noexcept;

private:

    void configTLS();
        
    void acceptNext();

    void createSession(tcp::socket);

    void onSessionClosed(const SessionPtr&);

private:
    std::unordered_set<SessionPtr> m_sessions;

    asio::io_context& m_ioc;

    asio::strand<asio::io_context::executor_type> m_strand;

    tcp::acceptor m_acceptor;

    ssl::context m_tlsContext;

    MeasurementQueueView r_dataOutput;
    AnchorConnectionQueueView r_metadataOutput;
};

#endif // !STATION_H
