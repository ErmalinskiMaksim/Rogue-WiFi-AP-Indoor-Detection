#ifndef WIFI_RX_DATA_PARSER_H
#define WIFI_RX_DATA_PARSER_H

#include "Common.h"

enum class Bandwidth : uint8_t {
    BW20MHZ = 0x00U, BW40MHZ = 0x01U, UNKNOWN = 0xFFU
}; 

struct WifiRxExtendedData {
    uint8_t rate{};
    uint8_t sig_mode{};
    Bandwidth cwb{};
    uint8_t mcs{};

    bool smoothing{};
    bool not_sounding{};
    uint8_t aggregation{};
    uint8_t stbc{};

    bool fec_coding{};
    bool sgi{};
    int8_t noise_floor{};
    uint8_t ampdu_cnt{};
};

struct WifiRxBasicData {
    RssiType rssi{};
    Bandwidth bandwidth{};
    uint8_t channel{};
    uint8_t secondary_channel{};
};

class WifiRxDataParser {
public:
    struct Rx {
        uint8_t raw_rssi;
        uint8_t bw_flag;
        uint8_t channels;
    };

    struct RxExt {
        uint8_t flags1;
        uint8_t flags2;
        uint8_t flags3;
        uint8_t raw_noise;
    };

    static WifiRxBasicData parseBasic(Rx in) {
        return {
            .rssi               = static_cast<int8_t>(in.raw_rssi),
            .bandwidth          = parseBandwidth(in.bw_flag & 0x01),
            .channel            = static_cast<uint8_t>((in.channels >> 4) & 0x0F),
            .secondary_channel  = static_cast<uint8_t>(in.channels & 0x0F),
        };
    }

    static WifiRxExtendedData parseExtended(RxExt in) {
        return {
            .rate           = static_cast<uint8_t>((in.flags1 >> 3) & 0x1F),
            .sig_mode       = static_cast<uint8_t>((in.flags1 >> 1) & 0x03),
            .cwb            = parseBandwidth       (in.flags1       & 0x01),

            .mcs            = static_cast<uint8_t>((in.flags2 >> 1) & 0x7F),
            .smoothing      = static_cast<bool>    (in.flags2       & 0x01),

            .not_sounding   = static_cast<bool>   ((in.flags3 >> 5) & 0x01),
            .aggregation    = static_cast<uint8_t>((in.flags3 >> 3) & 0x03),
            .stbc           = static_cast<uint8_t>((in.flags3 >> 2) & 0x01),
            .fec_coding     = static_cast<bool>   ((in.flags3 >> 1) & 0x01),
            .sgi            = static_cast<bool>    (in.flags3       & 0x01),

            .noise_floor    = static_cast<int8_t>  (in.raw_noise),
        };
    }

private:
    static Bandwidth parseBandwidth(uint8_t in) {
        switch (in) {
            case 0: return Bandwidth::BW20MHZ; 
            case 1: return Bandwidth::BW40MHZ; 
            default: return Bandwidth::UNKNOWN;
        }
    }
};

#endif
