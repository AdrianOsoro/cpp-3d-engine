// Encoding and decoding of the byte format in PROTOCOL.md. No sockets here.
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "core/biomes.hpp"
#include "core/grid.hpp"

namespace wire {

inline constexpr std::uint16_t version = 2;
inline constexpr std::size_t header_bytes = 5;
inline constexpr std::size_t max_frame_bytes = 65536;
inline constexpr std::size_t max_payload_bytes = max_frame_bytes - header_bytes;

enum class Type : std::uint8_t {
    hello = 0x01,
    get_section = 0x03,
    get_player_pos = 0x04,
    list_players = 0x05,
    get_status = 0x06,
    get_ground = 0x07,
    define_palette = 0x10,
    set_blocks = 0x11,
    fill_region = 0x12,
    done = 0x13,
    set_arrival = 0x14,
    set_biome = 0x16,
    define_model = 0x20,
    spawn_models = 0x21,
    move = 0x22,
    spawn_mobs = 0x23,
    walk_mobs = 0x24,
    remove = 0x25,
    get_places = 0x26,
    ok = 0x80,
    error = 0x81,
    progress = 0xc1,
};

struct FormatError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

using Bytes = std::vector<std::uint8_t>;

// Appends big-endian values to a byte buffer.
class Writer {
public:
    void u8(std::uint8_t value) { bytes_.push_back(value); }
    void u16(std::uint16_t value);
    void u32(std::uint32_t value);
    // C++20 and later guarantee two's complement, so this keeps the bit pattern of negative numbers.
    void i32(std::int32_t value) { u32(static_cast<std::uint32_t>(value)); }
    void f32(float value) { u32(std::bit_cast<std::uint32_t>(value)); }
    void f64(double value);
    void vec3(Vec3 value);
    void string(std::string_view text);

    std::span<const std::uint8_t> bytes() const { return bytes_; }

private:
    Bytes bytes_;
};

// Reads big-endian values; throws FormatError instead of reading past the end.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : rest_(bytes) {}

    std::uint8_t u8() { return take(1)[0]; }
    std::uint16_t u16();
    std::uint32_t u32();
    std::uint64_t u64();
    float f32();
    double f64();
    std::string string();
    bool empty() const { return rest_.empty(); }

private:
    std::span<const std::uint8_t> take(std::size_t count);

    std::span<const std::uint8_t> rest_;
};

// A section is sent as runs of equal cells: u16 count, u16 block, until 4096 cells are covered.
void write_runs(Writer& out, ConstSection cells);
std::array<BlockId, section_cells> read_runs(Reader& in);

// The payload of SET_BIOME for one chunk; x and z are its corner within the region, in blocks.
Writer biomes_of_chunk(int chunk_x, int chunk_z, const biome::Plan& plan, int x, int z);

struct Frame {
    Type type;
    std::uint32_t request_id;
    Bytes payload;
};

void append_frame(Bytes& out, Type type, std::uint32_t request_id, std::span<const std::uint8_t> payload);

// Turns a stream of bytes, however it was split up, back into frames.
class FrameParser {
public:
    void append(std::span<const std::uint8_t> bytes);
    std::optional<Frame> next();

private:
    Bytes buffer_;
    std::size_t used_ = 0;
};

}  // namespace wire
