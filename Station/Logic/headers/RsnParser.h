#ifndef RSN_PARSER_H
#define RSN_PARSER_H

#include "ByteReader.h"
#include <optional>
#include <unordered_set>

struct CipherSuite {
    uint8_t oui[3];
    uint8_t type;

    auto operator<=>(const CipherSuite&) const = default;
};

struct AkmSuite {
    uint8_t oui[3];
    uint8_t type;

    auto operator<=>(const AkmSuite&) const = default;
};

struct RsnCapabilities {
    bool preauthentication;
    bool no_pairwise;
    bool ptksa_replay_counter;
    bool gtksa_replay_counter;

    bool mfpr; // Management Frame Protection Required
    bool mfpc; // Management Frame Protection Capable

    uint8_t raw_low;
    uint8_t raw_high;

    auto operator<=>(const RsnCapabilities&) const = default;
};

struct RsnFingerprint {
    uint16_t version;

    CipherSuite group_cipher;
    std::vector<CipherSuite> pairwise_ciphers;
    std::vector<AkmSuite> akm_suites;

    std::optional<RsnCapabilities> capabilities;

    std::vector<std::array<uint8_t, 16>> pmkids;

    std::optional<CipherSuite> group_management_cipher;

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

        auto hash_cipher = [&hash_bytes](const auto& cipher) {
            hash_bytes(cipher.oui, sizeof(cipher.oui));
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
            combine(c.raw_low);
            combine(c.raw_high);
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

class RsnParser {
public:
    static bool parse(std::span<const uint8_t> data, RsnFingerprint& out)
    {
        Reader reader(data);

        uint16_t count;

        if (!reader.readU16LE(out.version) ||
            out.version != 1)
            return false;

        if (!parseCipherSuite(reader, out.group_cipher))
            return false;

        if (!reader.readU16LE(count))
            return false;

        if (count > reader.remaining() / 4)
            return false;

        out.pairwise_ciphers.reserve(count);

        for (uint16_t i = 0; i < count; ++i) {
            CipherSuite suite;

            if (!parseCipherSuite(reader, suite))
                return false;

            out.pairwise_ciphers.push_back(suite);
        }

        if (!reader.readU16LE(count))
            return false;

        if (count > reader.remaining() / 4)
            return false;

        out.akm_suites.reserve(count);

        for (uint16_t i = 0; i < count; ++i) {
            AkmSuite suite;

            if (!parseAkmSuite(reader, suite))
                return false;

            out.akm_suites.push_back(suite);
        }

        // Remaining optional RSN fields should be parsed
        // according to their presence and lengths.

        return true;
    }
private:
    static bool parseCipherSuite(Reader& reader, CipherSuite& out) {
        return reader.readBytes(out.oui, 3) &&
               reader.readU8(out.type);
    }

    static bool parseAkmSuite(Reader& reader, AkmSuite& out) {
        return reader.readBytes(out.oui, 3) &&
               reader.readU8(out.type);
    }
};

using RsnFingerprintSet = std::unordered_set<RsnFingerprint, RsnFingerprintHash>;

#endif // !RSN_PARSER_H
