#ifndef APPLICATION_SESSION_H
#define APPLICATION_SESSION_H

#include "ApplicationLogic.h"

#include <boost/asio.hpp>
#include <openssl/rand.h>

class ApplicationSession {
public:
    using Packet = std::vector<uint8_t>;
    using PacketView = std::span<const uint8_t>;
    using SendFunction = std::function<void(Packet)>;

    enum class State {
        AwaitingAuth,
        Active,
        Closed
    };

    explicit ApplicationSession(MeasurementQueue&);

    Result process(PacketView, const SendFunction&);

    void close() noexcept;

    State state() const noexcept;

    uint32_t sessionId() const noexcept;

private:

    static void appendU32LE(Packet& packet, uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            packet.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }

    static void appendU64LE(Packet& packet, uint64_t value) {
        for (unsigned i = 0; i < 8; ++i)
            packet.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }

    static uint32_t decodeU32LE(PacketView data, size_t offset) {
        return  (uint32_t(data[offset]))
            |   (uint32_t(data[offset + 1]) << 8)
            |   (uint32_t(data[offset + 2]) << 16)
            |   (uint32_t(data[offset + 3]) << 24);
    }

    Result processAuth(PacketView, const SendFunction&);

    Result processSync(PacketView, const SendFunction&);

    Result processMeasurement(PacketView);

private:
    uint32_t m_sessionId;

    State m_state;

    MeasurementQueue& m_queue;
};

#endif // !APPLICATION_SESSION_H
