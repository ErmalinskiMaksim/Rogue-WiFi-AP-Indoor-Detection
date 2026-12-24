#include "Session.h"
#include <iostream>

Session::Session(tcp::socket socket, ssl::context& tls_context, PacketHandler pHandler, CloseHandler cHandler)
    : m_stream(std::move(socket), tls_context)
    , m_onPacket(std::move(pHandler))
    , m_onClose(std::move(cHandler))
{
}

/* Starts a TLS session */
void Session::start() noexcept {
    m_stream.async_handshake(
        ssl::stream_base::server,
        [self = shared_from_this()](const Error& ec) {
            if (ec) {
                self->fail("TLS handshake", ec);
                return;
            }

            self->readHeader();
        }
    );
}

/* Asynchronously sends a packet */
void Session::send(Packet packet) {
    asio::post(m_stream.get_executor()
        , [self = shared_from_this()
            , packet = std::move(packet)]() mutable {
            if (self->m_closed)
                return;

            if (packet.size() > MAX_PACKET_SIZE) {
                self->close();
                return;
            }

            auto len = packet.size();

            Packet framed;
            framed.reserve(HEADER_SIZE + len);

            /* Add a 4-byte big-endian length header. */
            for (int i = HEADER_SIZE - 1; i >= 0; --i) {
                framed.push_back(
                    static_cast<uint8_t>((len >> (i * 8)) & 0xff)
                );
            }

            framed.insert(framed.end(), packet.begin(), packet.end());

            if (framed.size() > MAX_QUEUED_BYTES - self->m_queuedBytes) {
                self->close();
                return;
            }

            self->m_queuedBytes += framed.size();

            const bool idle = self->m_writeQueue.empty();

            self->m_writeQueue.push_back(std::move(framed));

            if (idle)
                self->writeNext();
        });
}

/* TLS session termination front-end */
void Session::close() noexcept {
    asio::post(m_stream.get_executor()
        , [self = shared_from_this()]() {
            self->closeImpl();
        });
}

/* Separates out and reads a packet header */
void Session::readHeader() {
    if (m_closed)
        return;

    asio::async_read(m_stream, asio::buffer(m_header)
        , [self = shared_from_this()](const Error& ec, size_t) {
            if (ec) {
                self->fail("Read header", ec);
                return;
            }

            /* Extract the payload length from the header: [len][payload] */
            auto length = (uint32_t(self->m_header[0]) << 24)
                        | (uint32_t(self->m_header[1]) << 16)
                        | (uint32_t(self->m_header[2]) << 8)
                        | (uint32_t(self->m_header[3]));

            if (length > MAX_PACKET_SIZE) {
                self->closeImpl();
                return;
            }

            self->m_incoming.resize(length);

            if (length == 0 || length > MAX_PACKET_SIZE) {
                self->closeImpl();
                return;
            }

            self->readBody();
        }
    );
}

/* Reads a packet's body */
void Session::readBody() {
    asio::async_read(m_stream, asio::buffer(m_incoming)
        , [self = shared_from_this()](const Error& ec, size_t) {
            if (ec) {
                self->fail("Read body", ec);
                return;
            }

            self->dispatchPacket();
        }
    );
}

/* Main packet processing logic */
void Session::dispatchPacket() {
    Packet packet = std::move(m_incoming);

    m_incoming.clear();

    if (m_onPacket) {
        const HandlerResult result =
            m_onPacket(shared_from_this(), std::move(packet));

        if (result != HandlerResult::Success) {
            closeImpl();
            return;
        }
    }

    readHeader();
}

/* Writes a portion of a packet at a time */
void Session::writeNext() {
    if (m_closed || m_writeQueue.empty())
        return;

    asio::async_write(m_stream, asio::buffer(m_writeQueue.front())
        , [self = shared_from_this()](const Error& ec, size_t) {
            if (ec) {
                self->fail("Write", ec);
                return;
            }

            self->m_queuedBytes -= self->m_writeQueue.front().size();

            self->m_writeQueue.pop_front();

            if (!self->m_writeQueue.empty())
                self->writeNext();
        }
    );
}

void Session::fail(const char* operation, const Error& ec) noexcept {
    if (m_closed)
        return;

    std::cerr << operation << ": " << ec.message() << '\n';

    closeImpl();
}

/* TLS session termination backend-end */
void Session::closeImpl() noexcept {
    if (m_closed)
        return;

    m_closed = true;

    Error ignored;

    m_stream.lowest_layer().cancel(ignored);
    m_stream.lowest_layer().shutdown(tcp::socket::shutdown_both, ignored);
    m_stream.lowest_layer().close(ignored);

    // m_writeQueue.clear();
    m_queuedBytes = 0;

    if (m_onClose) {
        auto handler = std::move(m_onClose);
        handler(shared_from_this());
    }
}
