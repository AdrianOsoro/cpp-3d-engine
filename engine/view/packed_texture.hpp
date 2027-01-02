// A picture as a model wears it, packed with all its smaller ones and ready for the graphics card: what the converter makes once, a .shape file keeps and a renderer takes.
// It takes the place of an Image, a Relief or a NumberImage, which a card without these formats gets back from it.
//   colours   one layer BC7
//   shares    one layer BC7, or BC4 if whoever wears it reads red alone: then the other numbers are gone
//   normals   two layers BC5: x and y, and how uneven the surface is within the point (see with_smaller_ones() in number_image.hpp). BC7 would hold all three in half the
//             room, but its normals lean up to three times as far beside the true ones, and a shiny surface shows that
//   relief    two layers BC5: the two slopes, and how uneven and how rough
#pragma once

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/view/number_image.hpp"
#include "engine/view/packed_picture.hpp"
#include "engine/view/relief.hpp"
#include "engine/view/texture.hpp"

namespace engine {

enum class PictureKind : std::uint8_t { colours, relief, shares, normals };

struct PackedTexture {
    PictureKind kind = PictureKind::colours;
    std::vector<PackedPicture> layers;  // none: there is no picture
    bool empty() const { return layers.empty(); }
    int width() const { return layers.front().sizes.front().width; }
    int height() const { return layers.front().sizes.front().height; }
    std::size_t bytes() const;
};
// Throws std::invalid_argument if it has not the layers that its kind asks for, or not all sizes down to a single point, or one has another number of blocks than it should.
void must_fit(const PackedTexture& texture);

PackedTexture packed_texture(const Image& colours, Jobs& jobs);
PackedTexture packed_texture(const Relief& relief, Jobs& jobs);
enum class NumbersRead : std::uint8_t { all, red };  // which of them anybody reads. Of normals always all
PackedTexture packed_texture(const NumberImage& numbers, Jobs& jobs, NumbersRead reads = NumbersRead::all);

// All sizes as the card would have been given them without packing, four bytes a point.
std::vector<Image> unpacked_sizes(const PackedTexture& texture, Jobs& jobs);
// The picture that was packed, nearly as it was: for whoever takes none that are packed.
std::variant<Image, Relief, NumberImage> plain(const PackedTexture& texture);

}  // namespace engine
