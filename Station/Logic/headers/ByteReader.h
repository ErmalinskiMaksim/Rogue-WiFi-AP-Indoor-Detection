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

using ByteData = std::span<const uint8_t>;

class Reader {
public:
    explicit Reader(ByteData data);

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
    ByteData m_data;
    size_t m_offset;
};

#endif
