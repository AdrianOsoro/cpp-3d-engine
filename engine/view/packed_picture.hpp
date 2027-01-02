// Pictures as the graphics card reads them without unpacking: blocks of 4 x 4 points in 16 bytes (or 8), a quarter of the room (or an eighth). Less room, and
// less that the card has to fetch for each point of the screen. What a block may say is laid down in the Khronos Data Format Specification:
//   colours       BC7   red, green, blue and how solid, 16 bytes
//   two_numbers   BC5   two numbers that have nothing to do with each other, 16 bytes: x and y of a normal, the slopes of a relief, how rough and how metal
//   one_number    BC4   one number, 8 bytes
// The same picture gives the same bytes on every computer and with any number of threads.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/surface_maps.hpp"
#include "engine/view/texture.hpp"

namespace engine {

enum class Packing : std::uint8_t { colours, two_numbers, one_number };

// What mistakes count. `eye`: of colours of a screen, where a wrong brightness is seen sooner than a wrong tint. `numbers`: of data, each of the four alike.
enum class PackedFor : std::uint8_t { eye, numbers };

struct PackedSize {
    int width = 0, height = 0;         // in points, and no multiple of 4 if the picture is none
    std::vector<std::uint8_t> blocks;  // from the upper left, row by row. Those at the right and lower edge may reach beyond the picture
};
struct PackedPicture {
    Packing packing = Packing::colours;
    std::vector<PackedSize> sizes;  // the largest first
};

struct PictureView {  // four numbers for each point, whosoever they are
    int width = 0, height = 0;
    std::span<const std::uint8_t> points;
};
inline PictureView view_of(const Image& image) { return {image.width, image.height, image.rgba}; }
inline PictureView view_of(const NumberImage& image) { return {image.width, image.height, image.rgba}; }
inline PictureView view_of(const Relief& relief) { return {relief.width, relief.height, relief.points}; }
template <typename Kind>
std::vector<PictureView> views_of(const std::vector<Kind>& sizes) {
    std::vector<PictureView> out;
    out.reserve(sizes.size());
    for (const Kind& one : sizes) {
        out.push_back(view_of(one));
    }
    return out;
}

// `sizes`: the picture and its smaller ones, as with_smaller_ones() makes them, or only the first of those. `which`, `first` and `second`: of the four numbers, 0 to 3.
// All throw std::invalid_argument if there is no picture, one does not fit, or is not half as large as the one before it.
PackedPicture pack_colours(std::span<const PictureView> sizes, Jobs& jobs, PackedFor judge = PackedFor::eye);
PackedPicture pack_two_numbers(std::span<const PictureView> sizes, int first, int second, Jobs& jobs);
PackedPicture pack_one_number(std::span<const PictureView> sizes, int which, Jobs& jobs);

std::size_t packed_bytes(Packing packing, int width, int height);  // of one size

// The points again, as the card reads them: BC7 to the byte, the others as the format says, and a card may be up to 2 of 255 beside that. Numbers that were not
// packed are 0, and the fourth 255. Throws std::invalid_argument if there are not as many blocks as the size says. Of BC7 it knows what is written here, modes 1,
// 5, 6 and 7; a block of any other kind comes out as 0, 0, 0, 0, which is what a card makes of one that says nothing.
Image unpacked(const PackedSize& size, Packing packing, Jobs& jobs);

}  // namespace engine
