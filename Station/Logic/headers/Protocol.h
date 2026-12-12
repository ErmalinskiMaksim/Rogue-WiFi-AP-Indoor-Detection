#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <variant>

#include "Common.h"
#include "ByteReader.h"
#include "RsnParser.h"

constexpr uint8_t MSG_AUTH = 0x01;
constexpr uint8_t MSG_SYNC = 0x02;
constexpr uint8_t MSG_MEAS = 0x03;

constexpr uint8_t MEAS_SNAPSHOT = 0x01;
constexpr uint8_t MEAS_CSI = 0x02;
constexpr uint8_t MEAS_MGMT = 0x03;

constexpr size_t MAX_PAYLOAD_SIZE = 2048;
constexpr size_t MAX_CSI_SIZE = 612;
constexpr size_t MAX_AP_COUNT = 20;
constexpr size_t MAX_SSID_SIZE = 32;
constexpr size_t MAX_RSN_SIZE = 64;

struct CsiMeasurement {
    int64_t timestamp_us{};
    uint64_t id{};

    Mac mac{};
    float compensation_gain{};

    RssiType rssi{};
    uint8_t rate{};
    uint8_t sig_mode{};
    uint8_t cwb{};
    uint8_t mcs{};
    bool smoothing{};

    bool not_sounding{};
    uint8_t aggregation{};
    uint8_t stbc{};
    bool fec_coding{};
    bool sgi{};

    int8_t noise_floor{};
    uint8_t ampdu_cnt{};
    uint8_t channel{};
    uint8_t secondary_channel{};

    std::vector<uint8_t> data;
};

struct WifiAccessPoint {
    Mac bssid{};
    RssiType rssi{};
    uint8_t primary_channel{};
    int8_t secondary_channel{};
    uint8_t authmode{};
    std::string ssid;
};

struct WifiSnapshot {
    int64_t timestamp_us{};
    uint64_t id{};
    std::vector<WifiAccessPoint> access_points;
};

struct MgmtMeasurement {
    int64_t timestamp_us;
    uint64_t id;

    uint8_t type;
    uint16_t rsn_original_length;
    uint8_t rsn_length;
    uint8_t rsn_truncated;
    RssiType rssi;
    uint8_t channel;
    uint8_t secondary_channel;

    Mac receiver;
    Mac transmitter;
    Mac bssid;

    uint16_t frame_control;
    uint16_t sequence_number;
    uint16_t reason_code;
    uint16_t beacon_interval;

    std::optional<RsnFingerprint> rsn_info;
    std::string ssid;
    std::vector<uint8_t> rsn;
};

using Measurement =
    std::variant<CsiMeasurement, WifiSnapshot, MgmtMeasurement>;

struct MeasurementEnvelope {
    uint32_t probe_id{};
    Timestamp received_at;
    WallTimestamp received_at_utc;
    Measurement measurement;
};

class ApplicationProtocol {
public:

    static Result parseMeasurement(
        uint32_t expected_session,
        std::span<const uint8_t> packet,
        Measurement& output)
    {
        if (packet.size() < 6 ||
            packet.size() > MAX_PAYLOAD_SIZE)
            return Result::InvalidPacket;

        Reader reader(packet);

        uint8_t type;
        uint8_t subtype;
        uint32_t session;

        if (!reader.readU8(type) ||
            !reader.readU8(subtype) ||
            !reader.readU32LE(session))
            return Result::InvalidPacket;

        if (type != MSG_MEAS)
            return Result::UnsupportedMessage;

        if (session != expected_session)
            return Result::InvalidSession;

        if (subtype == MEAS_CSI) {
            CsiMeasurement measurement;

            if (!parseCsi(reader, measurement))
                return Result::InvalidPacket;

            output = std::move(measurement);
            return Result::Success;
        }

        if (subtype == MEAS_SNAPSHOT) {
            WifiSnapshot snapshot;

            if (!parseSnapshot(reader, snapshot))
                return Result::InvalidPacket;

            output = std::move(snapshot);
            return Result::Success;
        }

        if (subtype == MEAS_MGMT) {
            MgmtMeasurement measurement;

            if (!parseMgmt(reader, measurement))
                return Result::InvalidPacket;

            output = std::move(measurement);
            return Result::Success;
        }

        return Result::UnsupportedMessage;
    }

private:

    static bool parseCsi(
        Reader& reader,
        CsiMeasurement& out)
    {
        uint8_t flags1, flags2, flags3;
        uint8_t raw_rssi, raw_noise;
        uint16_t data_length;

        if (!reader.readI64LE(out.timestamp_us) ||
            !reader.readU64LE(out.id) ||
            !reader.readBytes(out.mac.data(), 6) ||
            !reader.readFloatLE(out.compensation_gain) ||
            !reader.readU8(raw_rssi) ||
            !reader.readU8(flags1) ||
            !reader.readU8(flags2) ||
            !reader.readU8(flags3) ||
            !reader.readU8(raw_noise) ||
            !reader.readU8(out.ampdu_cnt) ||
            !reader.readU8(out.channel) ||
            !reader.readU16LE(data_length))
            return false;

        if (data_length > MAX_CSI_SIZE ||
            reader.remaining() != data_length)
            return false;

        out.rssi = static_cast<int8_t>(raw_rssi);

        out.rate = (flags1 >> 3) & 0x1F;
        out.sig_mode = (flags1 >> 1) & 0x03;
        out.cwb = flags1 & 0x01;

        out.mcs = (flags2 >> 1) & 0x7F;
        out.smoothing = flags2 & 0x01;

        out.not_sounding = (flags3 >> 5) & 0x01;
        out.aggregation = (flags3 >> 3) & 0x03;
        out.stbc = (flags3 >> 2) & 0x01;
        out.fec_coding = (flags3 >> 1) & 0x01;
        out.sgi = flags3 & 0x01;

        out.noise_floor = static_cast<int8_t>(raw_noise);

        out.secondary_channel = out.channel & 0x0F;
        out.channel = (out.channel >> 4) & 0x0F;

        return reader.readVector(out.data, data_length);
    }

    static bool parseSnapshot(
        Reader& reader,
        WifiSnapshot& out)
    {
        uint16_t count;

        if (!reader.readI64LE(out.timestamp_us) ||
            !reader.readU64LE(out.id) ||
            !reader.readU16LE(count))
            return false;

        if (count > MAX_AP_COUNT)
            return false;

        out.access_points.reserve(count);

        for (uint16_t i = 0; i < count; ++i) {
            WifiAccessPoint ap;

            uint8_t raw_rssi;
            uint8_t raw_secondary;
            uint8_t ssid_length;

            if (!reader.readBytes(ap.bssid.data(), 6) ||
                !reader.readU8(raw_rssi) ||
                !reader.readU8(ap.primary_channel) ||
                !reader.readU8(raw_secondary) ||
                !reader.readU8(ap.authmode) ||
                !reader.readU8(ssid_length))
                return false;

            if (ssid_length > MAX_SSID_SIZE)
                return false;

            ap.rssi = static_cast<RssiType>(raw_rssi);
            ap.secondary_channel =
                static_cast<int8_t>(raw_secondary);

            if (!reader.readString(ap.ssid, ssid_length))
                return false;

            out.access_points.push_back(std::move(ap));
        }

        return reader.remaining() == 0;
    }

    static bool parseMgmt(
        Reader& reader,
        MgmtMeasurement& out)
    {
        uint8_t raw_truncated;
        uint16_t rsn_original_len;

        if (!reader.readI64LE(out.timestamp_us) ||
            !reader.readU64LE(out.id) ||
            !reader.readU8(out.type) ||
            !reader.readBytes(out.receiver.data(), 6) ||
            !reader.readBytes(out.transmitter.data(), 6) ||
            !reader.readBytes(out.bssid.data(), 6) ||
            !reader.readU16LE(out.frame_control) ||
            !reader.readU16LE(out.sequence_number) ||
            !reader.readU16LE(out.reason_code) ||
            !reader.readU16LE(out.beacon_interval))
            return false;

        uint8_t ssid_length;

        if (!reader.readU8(ssid_length) ||
            ssid_length > MAX_SSID_SIZE)
            return false;

        if (!reader.readString(out.ssid, ssid_length))
            return false;

        if (!reader.readU16LE(rsn_original_len) ||
            !reader.readU8(raw_truncated) ||
            !reader.readU8(out.rsn_length))
            return false;

        if (raw_truncated > 1 ||
            out.rsn_length > MAX_RSN_SIZE ||
            out.rsn_length > reader.remaining())
            return false;

        out.rsn_original_length = rsn_original_len;
        out.rsn_truncated = raw_truncated != 0;

        if (!reader.readVector(out.rsn, out.rsn_length))
            return false;
        
        RsnFingerprint info;
        if (!out.rsn.empty() && RsnParser::parse(out.rsn, info)) {
            out.rsn_info = std::move(info);
        }

        /*
         * Parse RX metadata here.
         */
        uint8_t raw_rssi;
        uint8_t channels;

        if (!reader.readU8(raw_rssi) ||
            !reader.readU8(channels))
            return false;

        out.rssi = static_cast<int8_t>(raw_rssi);
        out.channel = (channels >> 4) & 0x0F;
        out.secondary_channel = channels & 0x0F;

        return reader.remaining() == 0;
    }
};

#endif
