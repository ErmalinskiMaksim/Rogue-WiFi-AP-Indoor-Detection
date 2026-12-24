#ifndef WIFI_FLAG_PARSER_H
#define WIFI_FLAG_PARSER_H

#include <cstdint>

enum class PhyMode {
    Unknown,
    IEEE80211b,
    IEEE80211g,
    IEEE80211a,
    IEEE80211n,
    IEEE80211ac,
    IEEE80211ax,
    IEEE80211lr
};

class WifiFlagParser {
public:
    static bool supportsPhy11b(uint16_t flag) noexcept {
        return flag & (1U << 0);
    }

    static bool supportsPhy11g(uint16_t flag) noexcept {
        return flag & (1U << 1);
    }

    static bool supportsPhy11n(uint16_t flag) noexcept {
        return flag & (1U << 2);
    }

    static bool supportsPhy11Lr(uint16_t flag) noexcept {
        return flag & (1U << 3);
    }

    static bool supportsPhy11a(uint16_t flag) noexcept {
        return flag & (1U << 4);
    }

    static bool supportsPhy11ac(uint16_t flag) noexcept {
        return flag & (1U << 5);
    }

    static bool supportsPhy11ax(uint16_t flag) noexcept {
        return flag & (1U << 6);
    }

    static bool supportsWps(uint16_t flag) noexcept {
        return flag & (1U << 7);
    }

    static bool supportsFtmResponder(uint16_t flag) noexcept {
        return flag & (1U << 8);
    }

    static bool supportsFtmInitiator(uint16_t flag) noexcept {
        return flag & (1U << 9);
    }

    static bool supportsakmDpp(uint16_t flag) noexcept {
        return flag & (1U << 10);
    }
};

#endif
