#include "ApplicationSession.h"
#include "Common.h"
#include <algorithm>

ApplicationSession::ApplicationSession(MeasurementQueue& queue)
    : m_sessionId(0)
    , m_state(State::AwaitingAuth)
    , m_queue(queue)
{
}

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
    m_state = State::Closed;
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

    MacHash hash;
    const auto session_id = static_cast<uint32_t>(hash(probe_mac) & 0xffffff);

    Packet response;
    response.reserve(5);

    response.push_back(MSG_AUTH);
    appendU32LE(response, session_id);

    m_sessionId = session_id;

    send(std::move(response));

    m_state = State::Active;

    return Result::Success;
}

Result ApplicationSession::processSync(
    PacketView packet,
    const SendFunction& send)
{
    if (m_state != State::Active)
        return Result::InvalidState;

    // [type:1][operation:1][session_id:4][timestamp:8]
    if (packet.size() != 14)
        return Result::InvalidPacket;

    const auto received_at = Clock::now();

    if (packet[1] != 0)
        return Result::InvalidPacket;

    const uint32_t session =
        decodeU32LE(packet, 2);

    if (session != m_sessionId)
        return Result::InvalidSession;

    const auto sent_at = Clock::now();

    const auto delta_us =
        std::chrono::duration_cast<MSec>(sent_at - received_at).count();

    Packet response;
    response.reserve(14);

    response.push_back(MSG_SYNC);
    response.push_back(0);

    appendU32LE(response, m_sessionId);
    appendU64LE(
        response,
        static_cast<uint64_t>(delta_us)
    );

    send(std::move(response));

    return Result::Success;
}

Result ApplicationSession::processMeasurement(
    PacketView packet)
{
    if (m_state != State::Active)
        return Result::InvalidState;

    Measurement measurement;

    const Result result =
        ApplicationProtocol::parseMeasurement(
            m_sessionId,
            packet,
            measurement
        );

    if (result != Result::Success)
        return result;

    MeasurementEnvelope envelope {
        .probe_id = m_sessionId,
        .received_at = Clock::now(),
        .received_at_utc = SystemClock::now(),
        .measurement = std::move(measurement),
    };

    if (!m_queue.push(std::move(envelope)))
        return Result::ProcessingError;

    return Result::Success;
}
