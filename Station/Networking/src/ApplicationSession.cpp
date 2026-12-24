#include "ApplicationSession.h"
#include "AnchorConnectionState.h"
#include "Common.h"
#include "Protocol.h"
#include <algorithm>

ApplicationSession::ApplicationSession(MeasurementQueueView dq, AnchorConnectionQueueView mq)
    : m_sessionId(0)
    , m_state(State::AwaitingAuth)
    , r_dataQueue(dq)
    , r_metadataQueue(mq)
{}

Result ApplicationSession::process(PacketView packet, const SendFunction& send)
{
    if (m_state == State::Closed)
        return Result::InvalidState;

    if (packet.empty())
        return Result::InvalidPacket;

    switch (packet[0]) {
    case MSG_AUTH:
        return processAuth(packet, send);

    case MSG_SYNC:
        return processSync(packet, send);

    case MSG_MEAS:
        return processMeasurement(packet);

    default:
        return Result::UnsupportedMessage;
    }
}

void ApplicationSession::close() noexcept {
    if (m_state == State::Closed)
        return;

    const bool wasActive = m_state == State::Active;
    const auto sessionId = m_sessionId;

    m_state = State::Closed;

    if (wasActive) {
        auto result = r_metadataQueue.get().push({
            .probe_id = sessionId,
            .state = AnchorConnectionState::Disconnected
        });

        if (!result) {
            // TODO: throw maybe
        }
    }

    m_sessionId = 0;
}

ApplicationSession::State ApplicationSession::state() const noexcept {
    return m_state;
}

uint32_t ApplicationSession::sessionId() const noexcept {
    return m_sessionId;
}

Result ApplicationSession::processAuth(
    PacketView packet,
    const SendFunction& send)
{
    if (m_state != State::AwaitingAuth)
        return Result::InvalidState;

    if (packet.size() != 7)
        return Result::InvalidPacket;

    Mac probe_mac;
    std::copy(packet.begin() + 1, packet.end(), probe_mac.begin());

    // TODO: replace with uint64
    const auto session_id = static_cast<AnchorId>(MacHash{}(probe_mac) & 0xffffff);

    Packet response;
    response.reserve(5);

    response.push_back(MSG_AUTH);
    appendU32LE(response, session_id);

    m_sessionId = session_id;

    send(std::move(response));

    m_state = State::Active;
    publishConnectionState(AnchorConnectionState::Connected);

    return Result::Success;
}

Result ApplicationSession::processSync(PacketView packet, const SendFunction& send)
{
    if (m_state != State::Active)
        return Result::InvalidState;

    // [type:1][operation:1][session_id:4][timestamp or RTT:8]
    if (packet.size() != 14)
        return Result::InvalidPacket;

    const auto received_at = Clock::now();
    const auto station_wall = SystemClock::now();

    const AnchorId session = decodeU32LE(packet, 2);
    if (session != m_sessionId)
        return Result::InvalidSession;

    // TODO: improve this attrocious switch
    switch(packet[1]) {
        case SYNC_OP_REQUEST: {
            m_sync.probe_timestamp_us = decode64LE(packet, 6);
            m_sync.station_unix_us = toUnixMicroseconds(station_wall);
            m_sync.pending = true;
            m_sync.state = SyncState::WaitingForReport;

            const auto sent_at = Clock::now();

            const auto delta_us =
                std::chrono::duration_cast<USec>(sent_at - received_at).count();

            Packet response;
            response.reserve(14);

            response.push_back(MSG_SYNC);
            response.push_back(SYNC_OP_RESPONSE);

            appendU32LE(response, m_sessionId);
            append64LE(response, delta_us);

            send(std::move(response));

            break;
        }
        case SYNC_OP_REPORT: {
            if (!m_sync.pending)
                return Result::InvalidState;
            const int64_t rtt_us = decode64LE(packet, 6);

            if (rtt_us < 0)
                return Result::InvalidPacket;

            // Estimate probe<->station clock offset.
            m_probeClock.unix_offset_us =
                m_sync.station_unix_us -
                m_sync.probe_timestamp_us -
                rtt_us / 2;
            // TODO: rtt/2 is not a perfect metric;
            // probably keep an average RTT to remove outliers

            m_probeClock.rtt_us = rtt_us;
            m_probeClock.synchronized = true;
            m_sync.state = SyncState::Idle;

            m_sync.pending = false;
            break;
        }
        default:
            return Result::InvalidPacket;
    }

    return Result::Success;
}

Result ApplicationSession::processMeasurement(
    PacketView packet)
{
    if (m_state != State::Active)
        return Result::InvalidState;

    MeasurementEnvelope envelope {
        .captured_at_us = 0, // will be parsed
        .captured_at_utc{}, // will be determined
        .id = 0, // will be parsed
        .received_at = Clock::now(),
        .received_at_utc = SystemClock::now(),
        .probe_id = m_sessionId,
        .measurement = Measurement{}, // will be parsed
    };

    auto result = 
        ApplicationProtocol::parseMeasurement(
            m_sessionId,
            packet,
            envelope
    );

    if (result != Result::Success)
        return result;

    if (auto utc = probeTimeToUnix(envelope.captured_at_us)) {
        envelope.captured_at_utc = *utc;
    } else {
        return Result::ProcessingError;
    }

    return publishMeasurement(std::move(envelope));
}

Result ApplicationSession::publishConnectionState(AnchorConnectionState state) {
    if(!r_metadataQueue.get().push({ .probe_id = m_sessionId, .state = state}))
        return Result::ProcessingError;

    return Result::Success;
}

Result ApplicationSession::publishMeasurement(MeasurementEnvelope&& envelope) {
    if (!r_dataQueue.get().push(std::move(envelope)))
        return Result::ProcessingError;

    return Result::Success;
} 

std::optional<WallTimestamp> ApplicationSession::probeTimeToUnix(ProbeTimestamp us) const {
    if (!m_probeClock.synchronized)
        return std::nullopt;

    return fromUnixMicroseconds(us + m_probeClock.unix_offset_us);
}
