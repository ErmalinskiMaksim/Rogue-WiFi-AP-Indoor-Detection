#ifndef RSN_PARSER_H
#define RSN_PARSER_H

#include "ByteReader.h"
#include <optional>
#include <unordered_set>

enum class Authmod : uint8_t {
    OPEN          = 0x00U,
    WEP           = 0x01U,
    WPA_PSK       = 0x02U,
    WPA2_PSK      = 0x03U,
    WPA_WPA2_PSK  = 0x04U,
    ENTERPRISE    = 0x05U,
    WPA2_ENTERPRISE = 0x06U,
    WPA3_PSK      = 0x07U,
    WPA2_WPA3_PSK = 0x08U,
    WAPI_PSK      = 0x09U,
    OWE           = 0x0AU,
    WPA3_ENTERPRISE = 0x0BU,
    WPA3_ENTERPRISE_192 = 0x0CU,
    UNKNOWN       = 0xFFU
};

enum class Cipher : uint8_t {
    NONE          = 0x00,
    WEP40         = 0x01,
    WEP104        = 0x02,
    TKIP          = 0x03,
    CCMP           = 0x04,
    TKIP_CCMP     = 0x05,
    AES_CMAC128  = 0x06,
    SMS4         = 0x07,
    GCMP         = 0x08,
    GCMP256      = 0x09,
    AES_GMAC128  = 0x0A,
    AES_GMAC256  = 0x0B,
    UNKNOWN      = 0x0F,
};

struct WifiSuite {
    std::array<uint8_t, 3> oui{};
    uint8_t type{};

    auto operator<=>(const WifiSuite&) const = default;
};

using WifiSuiteList = std::vector<WifiSuite>;

struct RsnCapabilities {
    bool preauthentication{};
    bool no_pairwise{};

    uint8_t ptksa_replay_counter{};
    uint8_t gtksa_replay_counter{};

    bool mfpr{};
    bool mfpc{};

    uint16_t raw{};

    auto operator<=>(const RsnCapabilities&) const = default;
};

struct RsnFingerprint {
    uint16_t version;

    WifiSuite group_cipher;
    WifiSuiteList pairwise_ciphers;
    WifiSuiteList akm_suites;

    std::optional<RsnCapabilities> capabilities;

    std::vector<std::array<uint8_t, 16>> pmkids;

    std::optional<WifiSuite> group_management_cipher;

    auto operator<=>(const RsnFingerprint&) const = default;
};

struct RsnFingerprintHash {
    size_t operator()(const RsnFingerprint& rsn) const noexcept {
        size_t seed = 0;

        auto combine = [&seed](size_t value) {
            seed ^= value + 0x9e3779b9 + (seed << 6) + (seed >> 2);
        };

        auto hash_bytes = [&combine](const uint8_t* data, size_t size) {
            for (size_t i = 0; i < size; ++i) {
                combine(data[i]);
            }
        };

        auto hash_cipher = [&hash_bytes](const WifiSuite& cipher) {
            hash_bytes(cipher.oui.data(), cipher.oui.size());
            hash_bytes(&cipher.type, sizeof(cipher.type));
        };

        // Version
        combine(rsn.version);

        // Group cipher
        hash_cipher(rsn.group_cipher);

        // Pairwise ciphers
        combine(rsn.pairwise_ciphers.size());
        for (const auto& cipher : rsn.pairwise_ciphers) {
            hash_cipher(cipher);
        }

        // AKM suites
        combine(rsn.akm_suites.size());
        for (const auto& akm : rsn.akm_suites) {
            hash_cipher(akm);
        }

        // Capabilities
        combine(rsn.capabilities.has_value());
        if (rsn.capabilities) {
            const auto& c = *rsn.capabilities;

            combine(c.preauthentication);
            combine(c.no_pairwise);
            combine(c.ptksa_replay_counter);
            combine(c.gtksa_replay_counter);
            combine(c.mfpr);
            combine(c.mfpc);
            combine(c.raw);
        }

        // PMKIDs
        combine(rsn.pmkids.size());
        for (const auto& pmkid : rsn.pmkids) {
            hash_bytes(pmkid.data(), pmkid.size());
        }

        // Group management cipher
        combine(rsn.group_management_cipher.has_value());
        if (rsn.group_management_cipher) {
            hash_cipher(*rsn.group_management_cipher);
        }

        return seed;
    }
};

using RsnFingerprintSet = std::unordered_set<RsnFingerprint, RsnFingerprintHash>;

class RsnParser {
public:

    static bool parse(ByteData data, RsnFingerprint& out) {
        Reader reader(data);

        RsnFingerprint result{};

        // Version.
        if (!reader.readU16LE(result.version) ||
            result.version != 1) {
            return false;
        }

        // Group cipher.
        if (!parseWifiSuite(reader, result.group_cipher))
            return false;

        // Pairwise cipher suites.
        if (!parseWifiSuiteList(reader, result.pairwise_ciphers)) {
            return false;
        }

        // AKM suites.
        if (!parseWifiSuiteList(reader, result.akm_suites)) {
            return false;
        }

        // Optional RSN capabilities.
        if (reader.remaining() == 0) {
            out = std::move(result);
            return true;
        }

        RsnCapabilities capabilities{};

        if (!parseCapabilities(reader, capabilities))
            return false;

        result.capabilities = capabilities;

        // Optional PMKID count and list.
        if (reader.remaining() == 0) {
            out = std::move(result);
            return true;
        }

        uint16_t pmkid_count;

        if (!reader.readU16LE(pmkid_count))
            return false;

        // Each PMKID occupies 16 bytes.
        if (pmkid_count > reader.remaining() / 16)
            return false;

        result.pmkids.reserve(pmkid_count);

        for (uint16_t i = 0; i < pmkid_count; ++i) {

            std::array<uint8_t, 16> pmkid{};

            if (!reader.readBytes(pmkid.data(), pmkid.size()))
                return false;

            result.pmkids.push_back(pmkid);
        }

        // Optional group management cipher.
        if (reader.remaining() == 4) {

            WifiSuite suite;

            if (!parseWifiSuite(reader, suite))
                return false;

            result.group_management_cipher = suite;
        }

        // No unexpected trailing data.
        // TODO: maybe use unexpected data as evidence
        if (reader.remaining() != 0)
            return false;

        out = std::move(result);

        return true;
    }
    static bool fromAuthMode(uint8_t authmode, uint8_t pairwise_cipher, uint8_t group_cipher, RsnFingerprint& out) {

        RsnFingerprint result{};

        auto mode = static_cast<Authmod>(authmode);

        result.version = 0;

        switch (mode) {

            case Authmod::OPEN:
            case Authmod::WEP:
                return false;

            case Authmod::WPA_PSK:
                result.akm_suites.push_back({ .oui = { 0x00, 0x50, 0xF2 }, .type = 2 });
                break;

            case Authmod::WPA2_PSK:
                result.akm_suites.push_back({ .oui = { 0x00, 0x0F, 0xAC }, .type = 2 });
                break;

            case Authmod::WPA_WPA2_PSK:
                result.akm_suites.push_back({ .oui = { 0x00, 0x50, 0xF2 }, .type = 2 });
                result.akm_suites.push_back({ .oui = { 0x00, 0x0F, 0xAC }, .type = 2 });
                break;

            case Authmod::WPA3_PSK:
                result.akm_suites.push_back({ .oui = { 0x00, 0x0F, 0xAC }, .type = 8 });
                break;

            case Authmod::WPA2_WPA3_PSK:
                result.akm_suites.push_back({ .oui = { 0x00, 0x0F, 0xAC }, .type = 2 });
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x0F, 0xAC }, .type = 8
                });
                break;

            case Authmod::OWE:
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x0F, 0xAC }, .type = 18
                });
                break;

            case Authmod::ENTERPRISE:
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x50, 0xF2 }, .type = 1
                });
                break;

            case Authmod::WPA2_ENTERPRISE:
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x0F, 0xAC }, .type = 1
                });
                break;

            case Authmod::WPA3_ENTERPRISE:
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x0F, 0xAC }, .type = 5
                });
                break;

            case Authmod::WPA3_ENTERPRISE_192:
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x0F, 0xAC }, .type = 12
                });
                break;

            case Authmod::WAPI_PSK:
                result.akm_suites.push_back({
                    .oui = { 0x00, 0x14, 0x72 }, .type = 1
                });
                break;

            default:
                return false;
        }

        // Pairwise cipher suites.
        if (!toCipherSuites(mode, pairwise_cipher, result.pairwise_ciphers)) {
            return false;
        }

        // Group cipher suite.
        WifiSuiteList group_suites;
        if (!toCipherSuites(mode, group_cipher, group_suites)) {
            return false;
        }

        // A group cipher is a single suite, not a list.
        if (group_suites.size() > 1)
            return false;

        if (!group_suites.empty())
            result.group_cipher = group_suites.front();

        out = std::move(result);
        return true;
    }
private:

    static bool toCipherSuites(Authmod authmode, uint8_t raw_cipher, WifiSuiteList& out) {
        out.clear();

        const auto cipher = static_cast<Cipher>(raw_cipher);

        if (cipher == Cipher::NONE)
            return true;

        if (cipher == Cipher::UNKNOWN)
            return false;

        if (cipher == Cipher::SMS4) {
            if (authmode != Authmod::WAPI_PSK)
                return false;

            out.push_back({ .oui = { 0x00, 0x14, 0x72 }, .type = 1});

            return true;
        }

        std::vector<uint8_t> types;

        switch (cipher) {
            case Cipher::WEP40:
                types = { 1 };
                break;

            case Cipher::TKIP:
                types = { 2 };
                break;

            case Cipher::CCMP:
                types = { 4 };
                break;

            case Cipher::WEP104:
                types = { 5 };
                break;

            case Cipher::TKIP_CCMP:
                types = { 2, 4 };
                break;

            case Cipher::AES_CMAC128:
                types = { 6 };
                break;

            case Cipher::GCMP:
                types = { 8 };
                break;

            case Cipher::GCMP256:
                types = { 9 };
                break;

            case Cipher::AES_GMAC128:
                types = { 11 };
                break;

            case Cipher::AES_GMAC256:
                types = { 12 };
                break;

            default:
                return false;
        }

        std::vector<std::array<uint8_t, 3>> ouis;

        switch (authmode) {
            case Authmod::WPA_PSK:
            case Authmod::ENTERPRISE:
                ouis.push_back({ 0x00, 0x50, 0xF2 });
                break;

            case Authmod::WPA_WPA2_PSK:
                ouis.push_back({ 0x00, 0x50, 0xF2 });
                ouis.push_back({ 0x00, 0x0F, 0xAC });
                break;

            case Authmod::OPEN:
            case Authmod::WEP:
            case Authmod::WAPI_PSK:
                return false;

            default:
                ouis.push_back({ 0x00, 0x0F, 0xAC });
                break;
        }

        for (const auto& oui : ouis) {
            for (const auto type : types) {
                out.push_back({
                    .oui = oui,
                    .type = type
                });
            }
        }

        return true;
    }

    static bool parseWifiSuiteList(Reader& reader, WifiSuiteList& out) {
        uint16_t count;

        if (!reader.readU16LE(count))
            return false;

        if (count > reader.remaining() / 4)
            return false;

        out.reserve(count);

        for (uint16_t i = 0; i < count; ++i) {

            WifiSuite suite;

            if (!parseWifiSuite(reader, suite))
                return false;

            out.push_back(suite);
        }

        return true;
    }

    static bool parseWifiSuite(Reader& reader, WifiSuite& out) {
        return reader.readBytes(out.oui.data(), 3)
            && reader.readU8(out.type);
    }

    static bool parseCapabilities(Reader& reader, RsnCapabilities& out) {
        if (!reader.readU16LE(out.raw))
            return false;

        const uint16_t caps = out.raw;

        out.preauthentication = (caps & (1u << 0)) != 0;
        out.no_pairwise = (caps & (1u << 1)) != 0;

        out.ptksa_replay_counter = (caps >> 2) & 0x03;
        out.gtksa_replay_counter = (caps >> 4) & 0x03;

        out.mfpr = (caps & (1u << 6)) != 0;
        out.mfpc = (caps & (1u << 7)) != 0;

        return true;
    }
};

#endif // !RSN_PARSER_H
