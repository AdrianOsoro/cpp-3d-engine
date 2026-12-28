// Small helpers to write and read numbers as bytes, shared by the tile files and the map reader.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace real {

// Small numbers of either sign become small unsigned ones.
constexpr std::uint64_t fold_sign(std::int64_t v) { return (static_cast<std::uint64_t>(v) << 1) ^ static_cast<std::uint64_t>(v >> 63); }
constexpr std::int64_t unfold_sign(std::uint64_t v) { return static_cast<std::int64_t>(v >> 1) ^ -static_cast<std::int64_t>(v & 1); }

class ByteWriter {
public:
    void byte(std::uint8_t v) { bytes_.push_back(v); }
    void count(std::uint64_t v) {  // seven bits at a time, the lowest first
        for (; v >= 0x80; v >>= 7) {
            byte(static_cast<std::uint8_t>(v | 0x80));
        }
        byte(static_cast<std::uint8_t>(v));
    }
    void whole(std::int64_t v) { count(fold_sign(v)); }
    void fixed32(std::uint32_t v) {
        for (int shift = 0; shift < 32; shift += 8) {
            byte(static_cast<std::uint8_t>(v >> shift));
        }
    }
    void real(float v) { fixed32(std::bit_cast<std::uint32_t>(v)); }
    void text(std::string_view v) {
        count(v.size());
        for (const char c : v) {
            byte(static_cast<std::uint8_t>(c));
        }
    }
    const std::vector<std::uint8_t>& bytes() const { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

// Throws std::runtime_error instead of reading past the end.
class ByteReader {
public:
    explicit ByteReader(std::span<const std::uint8_t> bytes) : at_(bytes.data()), end_(bytes.data() + bytes.size()) {}
    bool done() const { return at_ == end_; }
    std::uint8_t byte() {
        need(1);
        return *at_++;
    }
    std::uint64_t count() {
        std::uint64_t v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            const std::uint8_t b = byte();
            v |= static_cast<std::uint64_t>(b & 0x7f) << shift;
            if (b < 0x80) {
                return v;
            }
        }
        throw std::runtime_error("a number is too long");
    }
    std::int64_t whole() { return unfold_sign(count()); }
    std::uint32_t fixed32() {
        std::uint32_t v = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            v |= static_cast<std::uint32_t>(byte()) << shift;
        }
        return v;
    }
    float real() { return std::bit_cast<float>(fixed32()); }
    std::span<const std::uint8_t> take(std::uint64_t size) {
        need(size);
        const std::span<const std::uint8_t> part(at_, static_cast<std::size_t>(size));
        at_ += size;
        return part;
    }
    std::string text() {
        const auto part = take(count());
        return {reinterpret_cast<const char*>(part.data()), part.size()};
    }
    // How many items follow; each takes at least one byte, so a damaged count is refused before memory is taken for it.
    std::size_t items() {
        const std::uint64_t n = count();
        need(n);
        return static_cast<std::size_t>(n);
    }

private:
    void need(std::uint64_t size) const {
        if (size > static_cast<std::uint64_t>(end_ - at_)) {
            throw std::runtime_error("the data ends too early");
        }
    }
    const std::uint8_t* at_;
    const std::uint8_t* end_;
};

}  // namespace real
