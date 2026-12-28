#pragma once

#include <cstdint>
#include <filesystem>
#include <span>

// Three bytes for each pixel, row by row from the top.
void write_png(const std::filesystem::path& path, int width, int height, std::span<const std::uint8_t> rgb);
