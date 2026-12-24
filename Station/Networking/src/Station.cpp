#include "Station.h"

#include <iostream>

Station::Station(asio::io_context& ioc, unsigned short port, Error ec
        , MeasurementQueueView mq, AnchorConnectionQueueView cq)
    : m_ioc(ioc)
    , m_strand(asio::make_strand(ioc))
    , m_acceptor(ioc)
    , m_tlsContext(ssl::context::tls_server)
    , r_dataOutput(mq)
    , r_metadataOutput(cq)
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
    asio::dispatch(m_strand, [this] {
        Error ignored;
        m_acceptor.close(ignored);

        for (auto& session : m_sessions)
            session->close();
    });
}

bool Station::isOpen() const noexcept {
    return m_acceptor.is_open();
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
    m_tlsContext.use_certificate_chain_file(
        std::string(CERTS_DIR) + "/station.crt"
    );

    m_tlsContext.use_private_key_file(
        std::string(CERTS_DIR) + "/station.key",
        ssl::context::pem
    );

    m_tlsContext.load_verify_file(
        std::string(CERTS_DIR) + "/ca.crt"
    );

    m_tlsContext.set_verify_mode(
            ssl::verify_peer 
        |   ssl::verify_fail_if_no_peer_cert
    );
}

void Station::acceptNext() {
    m_acceptor.async_accept(
        asio::make_strand(m_ioc),
        asio::bind_executor(
            m_strand,
            [this](const Error& ec, tcp::socket socket) {
                if (!ec) {
                    createSession(std::move(socket));
                }
                else if (ec != asio::error::operation_aborted) {
                    std::cerr << "Accept error: "
                              << ec.message() << '\n';
                }

                if (m_acceptor.is_open())
                    acceptNext();
            }
        )
    );
}

void Station::createSession(tcp::socket socket) {
    auto application = std::make_shared<ApplicationSession>(
        r_dataOutput,
        r_metadataOutput
    );

    auto session = std::make_shared<Session>(
        std::move(socket),
        m_tlsContext,

        [application](
            SessionPtr client,
            Session::Packet packet
        ) -> HandlerResult {
            auto result = application->process(
                packet,
                [client](Session::Packet response) {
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
        },

        [this, application](SessionPtr client) {
            /* Runs on the session's strand */
            application->close();

            asio::post(m_strand, [this, client = std::move(client)] {
                m_sessions.erase(client);
            });
        }
    );

    m_sessions.insert(session);
    session->start();
}
void Station::onSessionClosed(const SessionPtr& session) {
    m_sessions.erase(session);
}
