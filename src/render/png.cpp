#include "render/png.hpp"

#include <zlib.h>

#include <fstream>
#include <stdexcept>
#include <string_view>
#include <vector>

void write_png(const std::filesystem::path& path, int width, int height, std::span<const std::uint8_t> rgb) {
    std::vector<std::uint8_t> rows;
    const auto stride = static_cast<std::size_t>(width) * 3;
    rows.reserve((stride + 1) * static_cast<std::size_t>(height));
    for (std::size_t y = 0; y < static_cast<std::size_t>(height); ++y) {
        // Filter 1: store each byte as the difference from the pixel to its left, which compresses far better.
        rows.push_back(1);
        for (std::size_t i = 0; i < stride; ++i) {
            const std::uint8_t left = i >= 3 ? rgb[y * stride + i - 3] : std::uint8_t{0};
            rows.push_back(static_cast<std::uint8_t>(rgb[y * stride + i] - left));
        }
    }
    uLongf size = compressBound(rows.size());
    std::vector<std::uint8_t> packed(size);
    if (compress2(packed.data(), &size, rows.data(), rows.size(), 6) != Z_OK) {
        throw std::runtime_error("cannot compress the image");
    }
    packed.resize(size);

    std::ofstream file(path, std::ios::binary);
    const auto put32 = [](std::vector<std::uint8_t>& out, std::uint32_t v) {
        for (int shift = 24; shift >= 0; shift -= 8) {
            out.push_back(static_cast<std::uint8_t>(v >> shift));
        }
    };
    const auto chunk = [&](std::string_view type, std::span<const std::uint8_t> data) {
        std::vector<std::uint8_t> out;
        put32(out, static_cast<std::uint32_t>(data.size()));
        out.insert(out.end(), type.begin(), type.end());
        out.insert(out.end(), data.begin(), data.end());
        put32(out, static_cast<std::uint32_t>(crc32(0, out.data() + 4, static_cast<uInt>(out.size() - 4))));
        file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    };
    file << "\x89PNG\r\n\x1a\n";
    std::vector<std::uint8_t> header;
    put32(header, static_cast<std::uint32_t>(width));
    put32(header, static_cast<std::uint32_t>(height));
    header.insert(header.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", header);
    chunk("IDAT", packed);
    chunk("IEND", {});
    if (!file) {
        throw std::runtime_error("cannot write " + path.string());
    }
}
