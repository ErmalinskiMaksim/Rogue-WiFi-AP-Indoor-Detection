#ifndef COMMON_H
#define COMMON_H

#include <array>
#include <chrono>
#include <cstdint>
#include <unordered_set>

using NSec = std::chrono::nanoseconds;
using MSec = std::chrono::milliseconds;
using Sec = std::chrono::seconds;
using Clock = std::chrono::steady_clock;
using SystemClock = std::chrono::system_clock;
using WallTimestamp = SystemClock::time_point;
using Timestamp = Clock::time_point;
using Mac = std::array<uint8_t, 6>;
using RssiType = int8_t;

struct Position {
    double x;
    double y;
};

inline int64_t toUnixNanoseconds(WallTimestamp timestamp) {
    return std::chrono::duration_cast<NSec>(
            timestamp.time_since_epoch()).count();
}

inline WallTimestamp fromUnixNanoseconds(int64_t timestamp_ns) {
    return WallTimestamp{
        std::chrono::duration_cast<SystemClock::duration>(
            NSec{timestamp_ns}
        )
    };
}

struct MacHash {
    inline size_t operator()(const Mac& mac) const noexcept {
        return (static_cast<size_t>(mac[0]) << 40) |
               (static_cast<size_t>(mac[1]) << 32)  |
               (static_cast<size_t>(mac[2]) << 24)  |
               (static_cast<size_t>(mac[3]) << 16)  |
               (static_cast<size_t>(mac[4]) << 8)  |
                static_cast<size_t>(mac[5]);
    }
};


template <typename ID>
static ID createIdFromMac(const Mac& mac) { 
    return static_cast<ID>(MacHash{}(mac));
}

using MacSet = std::unordered_set<Mac, MacHash>;

#endif // !COMMON_H
