#ifndef SESSION_H
#define SESSION_H

#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>

#include <deque>
#include <functional>
#include <memory>

namespace asio = boost::asio;
namespace ssl = asio::ssl;
using tcp = asio::ip::tcp;
using Error = boost::system::error_code;

static constexpr size_t HEADER_SIZE = 4;
static constexpr size_t MAX_PACKET_SIZE = 64 * 1024;
static constexpr size_t MAX_QUEUED_BYTES = 1024 * 1024;

struct PeerState {
    uint64_t probe_id = 0;
    uint32_t session_id = 0;

    bool authenticated = false;
};

enum class HandlerResult
{
    Success,
    InvalidPacket,
    ProcessingError
};

class Session;
using SessionPtr = std::shared_ptr<Session>;

class Session : public std::enable_shared_from_this<Session>
{
public:
    using Packet = std::vector<uint8_t>;
    using Header = std::array<uint8_t, HEADER_SIZE>;

    using PacketHandler = std::function<HandlerResult(SessionPtr, Packet)>;
    using CloseHandler = std::function<void(SessionPtr)>;

    Session(tcp::socket, ssl::context&, PacketHandler, CloseHandler);

    void start() noexcept;

    void send(Packet packet);
        
    void close() noexcept;

private:

    void readHeader();

    void readBody();

    void dispatchPacket();

    void writeNext();

    void fail(const char* operation, const Error& ec) noexcept;

    void closeImpl() noexcept;

private:
    ssl::stream<tcp::socket> m_stream;

    PacketHandler m_onPacket;
    CloseHandler m_onClose;

    Header m_header{};

    Packet m_incoming;

    std::deque<Packet> m_writeQueue;

    size_t m_queuedBytes = 0;

    bool m_closed = false;
};

#endif // !SESSION_H
