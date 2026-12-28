#include "net/wire.hpp"

#include <limits>

namespace wire {

void Writer::u8(std::uint8_t value) { bytes_.push_back(value); }

void Writer::u16(std::uint16_t value) {
    u8(static_cast<std::uint8_t>(value >> 8));
    u8(static_cast<std::uint8_t>(value & 0xff));
}

void Writer::u32(std::uint32_t value) {
    u16(static_cast<std::uint16_t>(value >> 16));
    u16(static_cast<std::uint16_t>(value & 0xffff));
}

// C++20 guarantees two's complement, so this keeps the bit pattern of negative numbers.
void Writer::i32(std::int32_t value) { u32(static_cast<std::uint32_t>(value)); }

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

std::uint8_t Reader::u8() { return take(1)[0]; }

std::uint16_t Reader::u16() {
    const auto b = take(2);
    return static_cast<std::uint16_t>((b[0] << 8) | b[1]);
}

std::uint32_t Reader::u32() {
    const std::uint32_t high = u16();
    return (high << 16) | u16();
}

std::string Reader::string() {
    const auto text = take(u16());
    return {text.begin(), text.end()};
}

std::vector<std::uint8_t> encode(const Frame& frame) {
    const std::size_t length = header_bytes + frame.payload.size();
    if (length > max_frame_bytes) {
        throw FormatError("message is too large to send");
    }
    Writer header;
    header.u32(static_cast<std::uint32_t>(length));
    header.u8(static_cast<std::uint8_t>(frame.type));
    header.u32(frame.request_id);
    std::vector<std::uint8_t> bytes = header.bytes();
    bytes.insert(bytes.end(), frame.payload.begin(), frame.payload.end());
    return bytes;
}

std::optional<Frame> take_frame(std::vector<std::uint8_t>& buffer) {
    constexpr std::size_t length_bytes = 4;
    if (buffer.size() < length_bytes) {
        return std::nullopt;
    }
    Reader reader(buffer);
    const std::size_t length = reader.u32();
    if (length < header_bytes || length > max_frame_bytes) {
        throw FormatError("illegal frame length " + std::to_string(length));
    }
    if (buffer.size() < length_bytes + length) {
        return std::nullopt;
    }
    const auto type = static_cast<Type>(reader.u8());
    const std::uint32_t request_id = reader.u32();
    const auto end = buffer.begin() + static_cast<std::ptrdiff_t>(length_bytes + length);
    Frame frame{type, request_id, {buffer.begin() + length_bytes + header_bytes, end}};
    buffer.erase(buffer.begin(), end);
    return frame;
}

}  // namespace wire
