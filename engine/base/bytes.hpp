// Numbers to bytes and back, always little-endian, so that a file means the same on every machine.
#pragma once

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace engine {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;

class ByteWriter {
public:
    template <std::unsigned_integral T>
    void number(T value) {
        if constexpr (std::endian::native == std::endian::big) {
            value = std::byteswap(value);
        }
        const auto raw = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(value);
        bytes_.insert(bytes_.end(), raw.begin(), raw.end());  // at once: a big car has forty million numbers
    }
    void signed_number(std::int32_t value) { number(static_cast<std::uint32_t>(value)); }
    void bytes(ByteView part) { bytes_.insert(bytes_.end(), part.begin(), part.end()); }
    void text(std::string_view value) {
        if (value.size() > 0xffff) {
            throw std::length_error("a text is too long to be saved");
        }
        number(static_cast<std::uint16_t>(value.size()));
        bytes_.insert(bytes_.end(), value.begin(), value.end());
    }
    std::size_t size() const { return bytes_.size(); }
    ByteView view() const { return bytes_; }
    Bytes take() { return std::move(bytes_); }

private:
    Bytes bytes_;
};

// Never reads past the end: a damaged file gives a std::runtime_error, not a crash.
class ByteReader {
public:
    explicit ByteReader(ByteView bytes) : left_(bytes) {}

    template <std::unsigned_integral T>
    T number() {
        const ByteView raw = bytes(sizeof(T));
        std::uint64_t value = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            value |= static_cast<std::uint64_t>(raw[i]) << (8 * i);
        }
        return static_cast<T>(value);
    }
    std::int32_t signed_number() { return static_cast<std::int32_t>(number<std::uint32_t>()); }
    ByteView bytes(std::size_t count) {
        if (count > left_.size()) {
            throw std::runtime_error("the data is cut short");
        }
        const ByteView part = left_.first(count);
        left_ = left_.subspan(count);
        return part;
    }
    std::string_view text() {
        const ByteView raw = bytes(number<std::uint16_t>());
        return {reinterpret_cast<const char*>(raw.data()), raw.size()};
    }
    std::size_t left() const { return left_.size(); }

private:
    ByteView left_;
};

// A checksum against damage, not against forgery. Each step can be undone, so a change within one group of eight bytes
// always changes the result.
inline std::uint64_t checksum(ByteView bytes) {
    constexpr std::uint64_t kStart = 0xcbf29ce484222325, kMultiplier = 0x9e3779b97f4a7c15;  // odd, so multiplying loses nothing
    std::uint64_t sum = kStart ^ bytes.size();
    const auto take = [&sum](const std::uint8_t* from, std::size_t many) {
        std::uint64_t group = 0;  // the first byte is the lowest, on every computer
        std::memcpy(&group, from, many);
        if constexpr (std::endian::native == std::endian::big) {
            group = std::byteswap(group);
        }
        sum = (sum ^ group) * kMultiplier;
        sum ^= sum >> 32;
    };
    const std::size_t whole = bytes.size() / 8 * 8;
    for (std::size_t at = 0; at < whole; at += 8) {  // eight at once: one by one took twice as long
        take(bytes.data() + at, 8);
    }
    if (whole < bytes.size()) {
        take(bytes.data() + whole, bytes.size() - whole);
    }
    return sum;
}

}  // namespace engine
