#include "net/wire.hpp"

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstring>
#include <limits>

namespace wire {
namespace {

template <std::unsigned_integral T>
constexpr T swap_if_little(T value) {
    if constexpr (std::endian::native == std::endian::little) {
        return std::byteswap(value);
    }
    return value;
}

template <std::unsigned_integral T>
void put(Bytes& out, T value) {
    value = swap_if_little(value);
    const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(value);
    out.insert(out.end(), bytes.begin(), bytes.end());
}

template <std::unsigned_integral T>
T get(std::span<const std::uint8_t> bytes) {
    T value;
    std::memcpy(&value, bytes.data(), sizeof value);
    return swap_if_little(value);
}

}  // namespace

void Writer::u16(std::uint16_t value) { put(bytes_, value); }
void Writer::u32(std::uint32_t value) { put(bytes_, value); }

void Writer::f64(double value) { put(bytes_, std::bit_cast<std::uint64_t>(value)); }

void Writer::vec3(Vec3 value) {
    i32(value.x);
    i32(value.y);
    i32(value.z);
}

void Writer::string(std::string_view text) {
    if (text.size() > std::numeric_limits<std::uint16_t>::max()) {
        throw FormatError("string is too long to send");
    }
    u16(static_cast<std::uint16_t>(text.size()));
    bytes_.insert(bytes_.end(), text.begin(), text.end());
}

std::span<const std::uint8_t> Reader::take(std::size_t count) {
    if (count > rest_.size()) {
        throw FormatError("message ended early");
    }
    const auto taken = rest_.first(count);
    rest_ = rest_.subspan(count);
    return taken;
}

std::uint16_t Reader::u16() { return get<std::uint16_t>(take(2)); }
std::uint32_t Reader::u32() { return get<std::uint32_t>(take(4)); }
std::uint64_t Reader::u64() { return get<std::uint64_t>(take(8)); }
float Reader::f32() { return std::bit_cast<float>(u32()); }
double Reader::f64() { return std::bit_cast<double>(u64()); }

std::string Reader::string() {
    const auto text = take(u16());
    return {text.begin(), text.end()};
}

void write_runs(Writer& out, ConstSection cells) {
    for (auto start = cells.begin(); start != cells.end();) {
        const auto end = std::find_if(start, cells.end(), [block = *start](BlockId cell) { return cell != block; });
        out.u16(static_cast<std::uint16_t>(end - start));
        out.u16(*start);
        start = end;
    }
}

std::array<BlockId, section_cells> read_runs(Reader& in) {
    std::array<BlockId, section_cells> cells;
    std::size_t filled = 0;
    while (filled < cells.size()) {
        const std::size_t count = in.u16();
        const BlockId block = in.u16();
        if (count == 0 || count > cells.size() - filled) {
            throw FormatError("runs do not cover a section exactly");
        }
        std::fill_n(cells.begin() + static_cast<std::ptrdiff_t>(filled), count, block);
        filled += count;
    }
    return cells;
}

Writer biomes_of_chunk(int chunk_x, int chunk_z, const biome::Plan& plan, int x, int z) {
    constexpr int kSide = 16 / biome::kCell;
    std::vector<biome::Kind> kinds;
    std::array<std::uint8_t, static_cast<std::size_t>(kSide) * kSide> columns{};
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const int at = static_cast<int>(i);
        const biome::Kind kind = plan.at(x + at % kSide * biome::kCell, z + at / kSide * biome::kCell);
        const auto found = std::ranges::find(kinds, kind);
        columns[i] = static_cast<std::uint8_t>(found - kinds.begin());
        if (found == kinds.end()) {
            kinds.push_back(kind);
        }
    }
    Writer out;
    out.i32(chunk_x);
    out.i32(chunk_z);
    out.u8(static_cast<std::uint8_t>(kinds.size()));
    for (const biome::Kind kind : kinds) {
        out.string(biome::colours_of(kind).name);
    }
    for (const std::uint8_t column : columns) {
        out.u8(column);
    }
    return out;
}

void append_frame(Bytes& out, Type type, std::uint32_t request_id, std::span<const std::uint8_t> payload) {
    if (payload.size() > max_payload_bytes) {
        throw FormatError("message is too large to send");
    }
    put(out, static_cast<std::uint32_t>(header_bytes + payload.size()));
    out.push_back(static_cast<std::uint8_t>(type));
    put(out, request_id);
    out.insert(out.end(), payload.begin(), payload.end());
}

void FrameParser::append(std::span<const std::uint8_t> bytes) {
    buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(used_));
    used_ = 0;
    buffer_.insert(buffer_.end(), bytes.begin(), bytes.end());
}

std::optional<Frame> FrameParser::next() {
    constexpr std::size_t length_bytes = 4;
    const auto unread = std::span<const std::uint8_t>(buffer_).subspan(used_);
    if (unread.size() < length_bytes) {
        return std::nullopt;
    }
    Reader reader(unread);
    const std::size_t length = reader.u32();
    if (length < header_bytes || length > max_frame_bytes) {
        throw FormatError("illegal frame length " + std::to_string(length));
    }
    if (unread.size() < length_bytes + length) {
        return std::nullopt;
    }
    const auto type = static_cast<Type>(reader.u8());
    const std::uint32_t request_id = reader.u32();
    const auto payload = unread.subspan(length_bytes + header_bytes, length - header_bytes);
    used_ += length_bytes + length;
    return Frame{type, request_id, {payload.begin(), payload.end()}};
}

}  // namespace wire
