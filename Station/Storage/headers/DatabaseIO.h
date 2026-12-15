#ifndef DATABASE_IO_H
#define DATABASE_IO_H

#include <bit>
#include <cstdint>
#include <cstring>
#include <expected>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

class Writer {
public:
    template<typename T>
        requires std::is_integral_v<T>
    void integer(T value)
    {
        using U = std::make_unsigned_t<T>;

        U bits;

        if constexpr (std::is_signed_v<T>) {
            bits = std::bit_cast<U>(value);
        } else {
            bits = value;
        }

        for (size_t i = 0; i < sizeof(T); ++i) {
            m_data.push_back(
                static_cast<uint8_t>(bits & U{0xFF})
            );

            bits >>= 8;
        }
    }

    void float32(float value)
    {
        static_assert(sizeof(float) == sizeof(uint32_t));
        static_assert(std::numeric_limits<float>::is_iec559);

        integer(std::bit_cast<uint32_t>(value));
    }

    void boolean(bool value)
    {
        integer<uint8_t>(value ? 1 : 0);
    }

    void bytes(std::span<const uint8_t> value)
    {
        m_data.insert(
            m_data.end(),
            value.begin(),
            value.end()
        );
    }

    void byteArray(std::span<const uint8_t> value)
    {
        if (value.size() >
            std::numeric_limits<uint32_t>::max()) {
            throw std::length_error("Byte array too large");
        }

        integer<uint32_t>(
            static_cast<uint32_t>(value.size())
        );

        bytes(value);
    }

    void string(const std::string& value)
    {
        byteArray(std::span{
            reinterpret_cast<const uint8_t*>(value.data()),
            value.size()
        });
    }

    const std::vector<uint8_t>& data() const noexcept
    {
        return m_data;
    }

    std::vector<uint8_t> take()
    {
        return std::move(m_data);
    }

private:
    std::vector<uint8_t> m_data;
};


class Reader {
public:
    explicit Reader(std::span<const uint8_t> data)
        : m_data(data)
    {
    }

    template<typename T>
        requires std::is_integral_v<T>
    std::expected<T, std::string> integer()
    {
        if (remaining() < sizeof(T)) {
            return std::unexpected("Unexpected end of data");
        }

        using U = std::make_unsigned_t<T>;

        U bits{};

        for (size_t i = 0; i < sizeof(T); ++i) {
            bits |= static_cast<U>(m_data[m_offset++])
                    << (i * 8);
        }

        if constexpr (std::is_signed_v<T>) {
            return std::bit_cast<T>(bits);
        } else {
            return bits;
        }
    }

    std::expected<float, std::string> float32()
    {
        auto bits = integer<uint32_t>();

        if (!bits) {
            return std::unexpected(bits.error());
        }

        return std::bit_cast<float>(*bits);
    }

    std::expected<bool, std::string> boolean()
    {
        auto value = integer<uint8_t>();

        if (!value) {
            return std::unexpected(value.error());
        }

        if (*value > 1) {
            return std::unexpected("Invalid boolean value");
        }

        return *value == 1;
    }

    std::expected<std::vector<uint8_t>, std::string>
    byteArray(uint32_t max_size)
    {
        auto size = integer<uint32_t>();

        if (!size) {
            return std::unexpected(size.error());
        }

        if (*size > max_size) {
            return std::unexpected("Byte array exceeds limit");
        }

        if (*size > remaining()) {
            return std::unexpected("Truncated byte array");
        }

        auto start = m_data.begin() + static_cast<long>(m_offset);
        std::vector<uint8_t> result(start, start + *size);

        m_offset += *size;

        return result;
    }

    std::expected<std::string, std::string>
    string(uint32_t max_size)
    {
        auto value = byteArray(max_size);

        if (!value) {
            return std::unexpected(value.error());
        }

        return std::string(
            reinterpret_cast<const char*>(value->data()),
            value->size()
        );
    }

    size_t remaining() const noexcept
    {
        return m_data.size() - m_offset;
    }

    bool empty() const noexcept
    {
        return remaining() == 0;
    }

private:
    std::span<const uint8_t> m_data;
    size_t m_offset{};
};

#endif
