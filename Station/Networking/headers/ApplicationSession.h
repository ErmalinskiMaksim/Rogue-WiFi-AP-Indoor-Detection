#ifndef APPLICATION_SESSION_H
#define APPLICATION_SESSION_H

#include "Protocol.h"
#include "AnchorConnectionState.h"

#include <boost/asio.hpp>
#include <functional>
#include <openssl/rand.h>

using MeasurementQueueView = std::reference_wrapper<MeasurementQueue>;
using AnchorConnectionQueueView = std::reference_wrapper<AnchorConnectionQueue>;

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

    explicit ApplicationSession(MeasurementQueueView, AnchorConnectionQueueView);

    Result process(PacketView, const SendFunction&);

    void close() noexcept;

    State state() const noexcept;

    uint32_t sessionId() const noexcept;

private:

    static void appendU32LE(Packet& packet, uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            packet.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }

    static void append64LE(Packet& packet, int64_t value) {
        const uint64_t bits = std::bit_cast<uint64_t>(value);

        for (int i = 0; i < 8; ++i)
            packet.push_back(static_cast<uint8_t>(bits >> (8 * i)));
    }

    static uint32_t decodeU32LE(PacketView data, size_t offset) {
        return  (uint32_t(data[offset]))
            |   (uint32_t(data[offset + 1]) << 8)
            |   (uint32_t(data[offset + 2]) << 16)
            |   (uint32_t(data[offset + 3]) << 24);
    }
    static int64_t decode64LE(PacketView data, size_t offset) {
        uint64_t bits = 0;

        for (auto i = 0uz; i < 8; ++i) {
            bits |= uint64_t(data[offset + i]) << (8 * i);
        }

        return std::bit_cast<int64_t>(bits);
    }

    Result processAuth(PacketView, const SendFunction&);

    Result processSync(PacketView, const SendFunction&);

    Result processMeasurement(PacketView);

    Result publishConnectionState(AnchorConnectionState);

    Result publishMeasurement(MeasurementEnvelope&&);

    std::optional<WallTimestamp> probeTimeToUnix(ProbeTimestamp) const;

private:
    enum class SyncState {
        Idle,
        WaitingForReport
    };
    struct Sync {
        int64_t probe_timestamp_us = 0;
        int64_t station_unix_us = 0;
        SyncState state = SyncState::Idle;
        bool pending = false;
    } m_sync;

    struct ProbeClock {
        int64_t unix_offset_us = 0;
        int64_t rtt_us = 0;
        bool synchronized = false;
    } m_probeClock;
    
    AnchorId m_sessionId;

    State m_state;

    MeasurementQueueView r_dataQueue;
    AnchorConnectionQueueView r_metadataQueue;
};

#endif // !APPLICATION_SESSION_H
