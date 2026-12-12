#ifndef BYTE_READER_H
#define BYTE_READER_H

#include <cstdint>
#include <vector>
#include <span>
#include <string>
#include <cstring>

enum class Result {
    Success,
    InvalidPacket,
    InvalidSession,
    UnsupportedMessage,
    InvalidState,
    ProcessingError
};

class Reader {
public:
    explicit Reader(std::span<const uint8_t> data);

    size_t remaining() const noexcept;

    bool readU8(uint8_t&) noexcept;

    bool readU16LE(uint16_t&) noexcept;

    bool readU32LE(uint32_t&) noexcept;

    bool readU64LE(uint64_t&) noexcept;

    bool readI64LE(int64_t&)  noexcept;

    bool readFloatLE(float&)  noexcept;

    bool readBytes(uint8_t*, size_t) noexcept;

    bool readVector(std::vector<uint8_t>&, size_t) noexcept;

    bool readString(std::string&, size_t) noexcept;

private:
    std::span<const uint8_t> m_data;
    size_t m_offset;
};

#endif
