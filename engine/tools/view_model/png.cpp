#include "engine/tools/view_model/png.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>
#include <string_view>

namespace viewer {

namespace {

using engine::Bytes;
using engine::ByteView;

void put32(Bytes& out, std::uint32_t number) {  // the highest byte first, as everywhere in PNG
    for (const int shift : {24, 16, 8, 0}) {
        out.push_back(static_cast<std::uint8_t>(number >> shift));
    }
}

// The two checksums that the format asks for: CRC-32 over each of its parts, and Adler-32 over the rows.
std::uint32_t crc_of(ByteView bytes) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> out{};
        for (std::uint32_t i = 0; i < out.size(); ++i) {
            out[i] = i;
            for (int bit = 0; bit < 8; ++bit) {
                out[i] = out[i] >> 1 ^ ((out[i] & 1) != 0 ? 0xedb88320U : 0U);
            }
        }
        return out;
    }();
    std::uint32_t sum = 0xffffffffU;
    for (const std::uint8_t byte : bytes) {
        sum = sum >> 8 ^ table[(sum ^ byte) & 0xff];
    }
    return ~sum;
}
std::uint32_t adler_of(ByteView bytes) {
    constexpr std::uint32_t kPrime = 65521;
    std::uint32_t a = 1, b = 0;
    for (const std::uint8_t byte : bytes) {
        a = (a + byte) % kPrime, b = (b + a) % kPrime;
    }
    return b << 16 | a;
}

void put_part(Bytes& out, std::string_view kind, ByteView data) {
    put32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t from = out.size();
    out.insert(out.end(), kind.begin(), kind.end());
    out.insert(out.end(), data.begin(), data.end());
    put32(out, crc_of(ByteView(out).subspan(from)));
}

}  // namespace

Bytes png_of(int width, int height, std::span<const std::uint8_t> rgb) {
    const auto wide = static_cast<std::size_t>(std::max(width, 0)) * 3, high = static_cast<std::size_t>(std::max(height, 0));
    if (wide == 0 || high == 0 || rgb.size() != wide * high) {
        throw std::invalid_argument("a picture needs three bytes for each of its pixels");
    }
    Bytes rows;
    rows.reserve((wide + 1) * high);
    for (std::size_t y = 0; y < high; ++y) {
        rows.push_back(0);  // the row stands there as it is
        const auto row = rgb.subspan(y * wide, wide);
        rows.insert(rows.end(), row.begin(), row.end());
    }
    Bytes stream{0x78, 0x01};  // zlib's beginning, and then pieces that are not packed: each says whether it is the last, its length, and that once more upside down
    constexpr std::size_t kPiece = 65535;
    for (std::size_t from = 0; from < rows.size(); from += kPiece) {
        const auto piece = ByteView(rows).subspan(from, std::min(kPiece, rows.size() - from));
        const auto length = static_cast<std::uint16_t>(piece.size()), other = static_cast<std::uint16_t>(~length);
        stream.insert(stream.end(), {static_cast<std::uint8_t>(from + piece.size() == rows.size() ? 1 : 0), static_cast<std::uint8_t>(length & 0xff), static_cast<std::uint8_t>(length >> 8),
                                     static_cast<std::uint8_t>(other & 0xff), static_cast<std::uint8_t>(other >> 8)});
        stream.insert(stream.end(), piece.begin(), piece.end());
    }
    put32(stream, adler_of(rows));

    Bytes out{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    Bytes header;
    put32(header, static_cast<std::uint32_t>(width));
    put32(header, static_cast<std::uint32_t>(height));
    header.insert(header.end(), {8, 2, 0, 0, 0});  // eight bits for each of three colours
    put_part(out, "IHDR", header);
    put_part(out, "IDAT", stream);
    put_part(out, "IEND", {});
    return out;
}

}  // namespace viewer
