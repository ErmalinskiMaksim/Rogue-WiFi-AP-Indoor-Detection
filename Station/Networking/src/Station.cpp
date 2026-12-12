#include "Station.h"
#include <iostream>

Station::Station(asio::io_context& ioc, unsigned short port, Error ec)
    : m_ioc(ioc)
    , m_acceptor(ioc)
    , m_tlsContext(ssl::context::tls_server)
    , m_measurements()
{
    configTLS();

    tcp::endpoint endpoint(tcp::v4(), port);

    m_acceptor.open(endpoint.protocol(), ec);
    if (ec) return;

    m_acceptor.set_option(asio::socket_base::reuse_address(true), ec);
    if (ec) return;

    m_acceptor.bind(endpoint, ec);
    if (ec) return;

    m_acceptor.listen(asio::socket_base::max_listen_connections, ec);
    if (ec) return;
}

void Station::start() {
    acceptNext();
}

void Station::stop() {
    Error ignored;

    m_acceptor.close(ignored);
    m_measurements.stop();
}

bool Station::isOpen() const noexcept {
    return m_acceptor.is_open();
}

MeasurementQueue& Station::measurements() noexcept {
    return m_measurements;
}

void Station::configTLS() {
    m_tlsContext.set_options(
            ssl::context::default_workarounds
        |   ssl::context::no_sslv2
        |   ssl::context::no_sslv3
        |   ssl::context::no_tlsv1
        |   ssl::context::no_tlsv1_1
        |   ssl::context::no_compression
    );

    m_tlsContext.use_certificate_chain_file("certs/station.crt");
    m_tlsContext.use_private_key_file("certs/station.key", ssl::context::pem);
    m_tlsContext.load_verify_file("certs/probes-ca.crt");

    m_tlsContext.set_verify_mode(
            ssl::verify_peer 
        |   ssl::verify_fail_if_no_peer_cert
    );
}

void Station::acceptNext() {
    m_acceptor.async_accept(
        asio::make_strand(m_ioc),

        [this](const Error& ec, tcp::socket socket) {

            if (!ec) {
                /* Start a new session application with a new probe */
                auto application = 
                    std::make_shared<ApplicationSession>(m_measurements);

                /* Start a new TLS session with a new probe */
                auto session = std::make_shared<Session>(
                        std::move(socket)
                    ,   m_tlsContext
                    ,   [application](std::shared_ptr<Session> client
                        ,   Session::Packet packet
                    ) -> HandlerResult {

                        auto result = 
                            application->process(packet, [client](Session::Packet response) {
                                client->send(std::move(response));
                            }
                        );

                        switch (result) {
                        case Result::Success:
                            return HandlerResult::Success;

                        case Result::ProcessingError:
                            return HandlerResult::ProcessingError;

                        default:
                            return HandlerResult::InvalidPacket;
                        }
                    }
                );

                session->start();

            } else if (ec != asio::error::operation_aborted) {
                std::cerr << "Accept error: " << ec.message() << '\n';
            }

            if (m_acceptor.is_open())
                acceptNext();
        }
    );
}

