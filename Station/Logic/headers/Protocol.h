#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <variant>

#include "Common.h"
#include "CommunicationQueue.h"
#include "ByteReader.h"
#include "RsnParser.h"
#include "WifiRxDataParser.h"

constexpr uint8_t MSG_AUTH = 0x01;
constexpr uint8_t MSG_SYNC = 0x02;
constexpr uint8_t MSG_MEAS = 0x03;

constexpr uint8_t SYNC_OP_REQUEST  = 0x00;
constexpr uint8_t SYNC_OP_RESPONSE = 0x01;
constexpr uint8_t SYNC_OP_REPORT   = 0x02;

constexpr uint8_t MEAS_SNAPSHOT = 0x01;
constexpr uint8_t MEAS_CSI = 0x02;
constexpr uint8_t MEAS_MGMT = 0x03;

constexpr size_t MAX_PAYLOAD_SIZE = 2048;
constexpr size_t MAX_CSI_SIZE = 612;
constexpr size_t MAX_AP_COUNT = 20;
constexpr size_t MAX_SSID_SIZE = 32;
constexpr size_t MAX_RSN_SIZE = 256;

using ObservationId = uint64_t;
using ProbeTimestamp = int64_t;

struct ApObservation {
    std::optional<std::string> ssid;
    std::optional<RsnFingerprint> rsn;
    std::optional<WifiRxExtendedData> rx_ext;
    WifiRxBasicData rx;
    Mac bssid{};
    uint16_t flags{};
};

struct CsiMeasurement {
    ApObservation ap;

    std::vector<uint8_t> data;

    float compensation_gain{};
    uint8_t agc_gain{};
    int8_t fft_gain{};
};

struct WifiSnapshot {
    std::vector<ApObservation> access_points;
};

struct MgmtMeasurement {
    ApObservation ap;

    Mac receiver;
    Mac transmitter;

    uint16_t frame_control;
    uint16_t sequence_number;
    uint16_t reason_code;
    uint16_t beacon_interval;

    uint8_t type;
};

using Measurement =
    std::variant<CsiMeasurement, WifiSnapshot, MgmtMeasurement>;

struct MeasurementEnvelope {
    ProbeTimestamp captured_at_us;
    WallTimestamp captured_at_utc;

    ObservationId id;

    Timestamp received_at;
    WallTimestamp received_at_utc;

    AnchorId probe_id{};
    Measurement measurement;
};

using MeasurementQueue = CommunicationQueue<MeasurementEnvelope>;


class ApplicationProtocol {
public:

    static Result parseMeasurement(
            uint32_t expected_session, ByteData packet, MeasurementEnvelope& output) {
        if (packet.size() < 6 || packet.size() > MAX_PAYLOAD_SIZE) {
            return Result::InvalidPacket;
        }

        Reader reader(packet);

        uint8_t type;
        uint8_t subtype;
        uint32_t session;

        if (!reader.readU8(type)
            || !reader.readU8(subtype)
            || !reader.readU32LE(session)) {
            return Result::InvalidPacket;
        }

        if (type != MSG_MEAS)
            return Result::UnsupportedMessage;

        if (session != expected_session)
            return Result::InvalidSession;

        MeasurementEnvelope envelope{};

        if (subtype == MEAS_CSI) {

            CsiMeasurement measurement;

            if (!parseCsi(reader, envelope, measurement))
                return Result::InvalidPacket;

            envelope.measurement = std::move(measurement);
        } else if (subtype == MEAS_SNAPSHOT) {

            WifiSnapshot snapshot;

            if (!parseSnapshot(reader, envelope, snapshot))
                return Result::InvalidPacket;

            envelope.measurement = std::move(snapshot);
        }
        else if (subtype == MEAS_MGMT) {

            MgmtMeasurement measurement;

            if (!parseMgmt(reader, envelope, measurement))
                return Result::InvalidPacket;

            envelope.measurement = std::move(measurement);
        }
        else {
            return Result::UnsupportedMessage;
        }

        // Preserve the envelope's externally supplied metadata.
        envelope.received_at = output.received_at;
        envelope.received_at_utc = output.received_at_utc;
        envelope.probe_id = output.probe_id;

        output = std::move(envelope);

        return Result::Success;
    }

private:

    static bool parseCsi(
            Reader& reader, MeasurementEnvelope& envelope, CsiMeasurement& out) {
        uint8_t raw_fft_gain;
        uint8_t raw_rssi;
        uint8_t flags1;
        uint8_t flags2;
        uint8_t flags3;
        uint8_t raw_noise;

        uint8_t channels;
        uint16_t data_length;

        out.ap.rx_ext.emplace();
        if (!reader.readI64LE(envelope.captured_at_us)
            || !reader.readU64LE(envelope.id)
            || !reader.readBytes(out.ap.bssid.data(), 6)
            || !reader.readFloatLE(out.compensation_gain)
            || !reader.readU8(out.agc_gain)
            || !reader.readU8(raw_fft_gain)
            || !reader.readU8(raw_rssi)
            || !reader.readU8(flags1)
            || !reader.readU8(flags2)
            || !reader.readU8(flags3)
            || !reader.readU8(raw_noise)
            || !reader.readU8(out.ap.rx_ext->ampdu_cnt)
            || !reader.readU8(channels)
            || !reader.readU16LE(data_length)) {
            return false;
        }

        if (data_length > MAX_CSI_SIZE ||
            reader.remaining() != data_length) {
            return false;
        }

        // Gain metadata.
        out.fft_gain = static_cast<int8_t>(raw_fft_gain);

        // RX metadata.
        out.ap.rx = WifiRxDataParser::parseBasic({
            .raw_rssi = raw_rssi,
            .bw_flag = flags1,
            .channels = channels,
        });

        // Extended RX metadata.
        out.ap.rx_ext = WifiRxDataParser::parseExtended({
            .flags1 = flags1,
            .flags2 = flags2,
            .flags3 = flags3,
            .raw_noise = raw_noise,
        });

        return reader.readVector(out.data, data_length);
    }

    static bool parseSnapshot(
            Reader& reader, MeasurementEnvelope& envelope, WifiSnapshot& out) {
        uint16_t count;

        if (!reader.readI64LE(envelope.captured_at_us)
            || !reader.readU64LE(envelope.id)
            || !reader.readU16LE(count)) {
            return false;
        }

        if (count > MAX_AP_COUNT)
            return false;

        out.access_points.reserve(count);

        for (uint16_t i = 0; i < count; ++i) {

            ApObservation ap;

            uint8_t raw_rssi;
            uint8_t channels;
            uint8_t authmode;
            uint8_t pairwise_cipher;
            uint8_t group_cipher;
            uint16_t flags;
            uint8_t ssid_length;

            if (!reader.readBytes(ap.bssid.data(), 6)
                || !reader.readU8(raw_rssi)
                || !reader.readU8(channels)
                || !reader.readU8(authmode)
                || !reader.readU8(pairwise_cipher)
                || !reader.readU8(group_cipher)
                || !reader.readU16LE(flags)
                || !reader.readU8(ssid_length)) {
                return false;
            }

            if (ssid_length > MAX_SSID_SIZE)
                return false;

            // AP flags.
            ap.flags = flags;

            // RX metadata
            ap.rx = WifiRxDataParser::parseBasic({
                .raw_rssi = raw_rssi,
                .bw_flag = 0xFF,
                .channels = channels,
            });

            // Application-level authentication mode.
            RsnFingerprint fingerprint;

            if (RsnParser::fromAuthMode(
                    authmode,
                    pairwise_cipher,
                    group_cipher,
                    fingerprint)) {
                ap.rsn = std::move(fingerprint);
            }

            // SSID.
            if (ssid_length > 0) {

                std::string ssid;

                if (!reader.readString(ssid, ssid_length))
                    return false;

                ap.ssid = std::move(ssid);
            }

            out.access_points.push_back(std::move(ap));
        }

        return reader.remaining() == 0;
    }

    static bool parseMgmt(
            Reader& reader, MeasurementEnvelope& envelope, MgmtMeasurement& out) {
        uint8_t raw_rssi;
        uint8_t flags1;
        uint8_t flags2;
        uint8_t flags3;
        uint8_t raw_noise;
        uint8_t channels;

        uint8_t ssid_length;
        uint8_t rsn_length;

        out.ap.rx_ext.emplace();
        if (!reader.readI64LE(envelope.captured_at_us)
            || !reader.readU64LE(envelope.id)
            || !reader.readU8(out.type)
            || !reader.readBytes(out.receiver.data(), 6)
            || !reader.readBytes(out.transmitter.data(), 6)
            || !reader.readBytes(out.ap.bssid.data(), 6)
            || !reader.readU16LE(out.frame_control)
            || !reader.readU16LE(out.sequence_number)
            || !reader.readU16LE(out.reason_code)
            || !reader.readU16LE(out.beacon_interval)) {
            return false;
        }

        // RX metadata.
        if (!reader.readU8(raw_rssi)
            || !reader.readU8(flags1)
            || !reader.readU8(flags2)
            || !reader.readU8(flags3)
            || !reader.readU8(raw_noise)
            || !reader.readU8(out.ap.rx_ext->ampdu_cnt)
            || !reader.readU8(channels)) {
            return false;
        }

        // RX metadata
        out.ap.rx = WifiRxDataParser::parseBasic({
            .raw_rssi = raw_rssi,
            .bw_flag = flags1,
            .channels = channels,
        });

        // Extended RX metadata.
        out.ap.rx_ext = WifiRxDataParser::parseExtended({
            .flags1 = flags1,
            .flags2 = flags2,
            .flags3 = flags3,
            .raw_noise = raw_noise,
        });

        // SSID.
        if (!reader.readU8(ssid_length)
            || ssid_length > MAX_SSID_SIZE) {
            return false;
        }

        if (ssid_length > 0) {

            std::string ssid;

            if (!reader.readString(ssid, ssid_length))
                return false;

            out.ap.ssid = std::move(ssid);
        }

        // RSN information element body.
        if (!reader.readU8(rsn_length))
            return false;

        // No RSN lenght check
        if (rsn_length > reader.remaining()) {
            return false;
        }

        if (rsn_length > 0) {

            std::vector<uint8_t> rsn;

            if (!reader.readVector(rsn, rsn_length))
                return false;

            RsnFingerprint fingerprint;

            if (RsnParser::parse(rsn, fingerprint)) {
                out.ap.rsn = std::move(fingerprint);
            }
        }

        return reader.remaining() == 0;
    }
};

#endif
