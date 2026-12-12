#include "ByteReader.h"

Reader::Reader(std::span<const uint8_t> data)
    : m_data(data)
    , m_offset(0)
{
}

size_t Reader::remaining() const noexcept {
    return m_data.size() - m_offset;
}

bool Reader::readU8(uint8_t& value) noexcept {
    if (remaining() < 1)
        return false;

    value = m_data[m_offset++];
    return true;
}

bool Reader::readU16LE(uint16_t& value) noexcept {
    if (remaining() < 2)
        return false;

    value = uint16_t(m_data[m_offset])
        | (uint16_t(m_data[m_offset + 1]) << 8);

    m_offset += 2;
    return true;
}

bool Reader::readU32LE(uint32_t& value) noexcept {
    if (remaining() < 4)
        return false;

    value = (uint32_t(m_data[m_offset]))
        |   (uint32_t(m_data[m_offset + 1]) << 8)
        |   (uint32_t(m_data[m_offset + 2]) << 16)
        |   (uint32_t(m_data[m_offset + 3]) << 24);

    m_offset += 4;
    return true;
}

bool Reader::readU64LE(uint64_t& value) noexcept {
    if (remaining() < 8)
        return false;

    value = 0;

    for (unsigned i = 0; i < 8; ++i)
        value |= uint64_t(m_data[m_offset + i]) << (i * 8);

    m_offset += 8;
    return true;
}

bool Reader::readI64LE(int64_t& value) noexcept {
    uint64_t raw;

    if (!readU64LE(raw))
        return false;

    value = std::bit_cast<int64_t>(raw);
    return true;
}

bool Reader::readFloatLE(float& value) noexcept {
    uint32_t raw;

    if (!readU32LE(raw))
        return false;

    value = std::bit_cast<float>(raw);
    return true;
}

bool Reader::readBytes(uint8_t* dst, size_t size) noexcept {
    if (remaining() < size)
        return false;

    std::memcpy(dst, m_data.data() + m_offset, size);
    m_offset += size;
    return true;
}

bool Reader::readVector(std::vector<uint8_t>& dst, size_t size) noexcept {
    if (remaining() < size)
        return false;

    dst.assign(m_data.begin() + m_offset, m_data.begin() + m_offset + size);

    m_offset += size;
    return true;
}

bool Reader::readString(std::string& dst, size_t size) noexcept {
    if (remaining() < size)
        return false;

    dst.assign(reinterpret_cast<const char*>(m_data.data() + m_offset), size);

    m_offset += size;
    return true;
}
