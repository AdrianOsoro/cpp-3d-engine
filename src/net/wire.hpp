// Encoding and decoding of the byte format in PROTOCOL.md. No sockets here.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace wire {

inline constexpr std::uint16_t version = 1;
inline constexpr std::size_t header_bytes = 5;
inline constexpr std::size_t max_frame_bytes = 65536;

enum class Type : std::uint8_t {
    hello = 0x01,
    set_block = 0x02,
    ok = 0x80,
    error = 0x81,
};

struct FormatError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Appends big-endian values to a byte buffer.
class Writer {
public:
    void u8(std::uint8_t value);
    void u16(std::uint16_t value);
    void u32(std::uint32_t value);
    void i32(std::int32_t value);
    void string(std::string_view text);

    const std::vector<std::uint8_t>& bytes() const { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

// Reads big-endian values; throws FormatError instead of reading past the end.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : rest_(bytes) {}

    std::uint8_t u8();
    std::uint16_t u16();
    std::uint32_t u32();
    std::string string();

private:
    std::span<const std::uint8_t> take(std::size_t count);

    std::span<const std::uint8_t> rest_;
};

struct Frame {
    Type type;
    std::uint32_t request_id;
    std::vector<std::uint8_t> payload;
};

std::vector<std::uint8_t> encode(const Frame& frame);

// Removes one whole frame from the front of `buffer`, or returns nothing if more bytes are needed.
std::optional<Frame> take_frame(std::vector<std::uint8_t>& buffer);

}  // namespace wire
