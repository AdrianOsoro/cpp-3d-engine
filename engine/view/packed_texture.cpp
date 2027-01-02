#include "engine/view/packed_texture.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr std::size_t kNumbersEach = 4;  // of a point

bool has_two_layers(PictureKind kind) { return kind == PictureKind::normals || kind == PictureKind::relief; }

bool is_packed_so(const PackedTexture& texture, Packing packing) {
    switch (texture.kind) {
        case PictureKind::colours: return packing == Packing::colours;
        case PictureKind::shares: return packing == Packing::colours || packing == Packing::one_number;
        case PictureKind::normals:
        case PictureKind::relief: return packing == Packing::two_numbers;
    }
    return false;
}

template <typename Kind>
PackedTexture two_layers(const std::vector<Kind>& sizes, PictureKind kind, int second_from, Jobs& jobs) {
    const std::vector<PictureView> views = views_of(sizes);
    PackedTexture out{kind, {}};
    out.layers.push_back(pack_two_numbers(views, 0, 1, jobs));
    out.layers.push_back(pack_two_numbers(views, 2, second_from, jobs));
    return out;
}

// One size, its layers put together. Of normals the second number of the second layer says nothing.
Image unpacked_size(const PackedTexture& texture, std::size_t size, Jobs& jobs) {
    Image out = unpacked(texture.layers[0].sizes[size], texture.layers[0].packing, jobs);
    if (has_two_layers(texture.kind)) {
        const Image more = unpacked(texture.layers[1].sizes[size], texture.layers[1].packing, jobs);
        for (std::size_t i = 0; i < out.rgba.size(); i += kNumbersEach) {
            out.rgba[i + 2] = more.rgba[i];
            out.rgba[i + 3] = texture.kind == PictureKind::relief ? more.rgba[i + 1] : 255;
        }
    }
    return out;
}

}  // namespace

std::size_t PackedTexture::bytes() const {
    std::size_t out = 0;
    for (const PackedPicture& layer : layers) {
        out = std::accumulate(layer.sizes.begin(), layer.sizes.end(), out, [](std::size_t sum, const PackedSize& one) { return sum + one.blocks.size(); });
    }
    return out;
}

void must_fit(const PackedTexture& texture) {
    if (texture.kind > PictureKind::normals || texture.layers.size() != (has_two_layers(texture.kind) ? 2 : 1)) {
        throw std::invalid_argument("a packed picture has not the layers that its kind asks for");
    }
    const std::vector<PackedSize>& first = texture.layers.front().sizes;
    for (const PackedPicture& layer : texture.layers) {
        if (!is_packed_so(texture, layer.packing) || layer.sizes.empty() || layer.sizes.size() != first.size()) {
            throw std::invalid_argument("a packed picture is packed in another way than its kind asks for");
        }
        for (std::size_t i = 0; i < layer.sizes.size(); ++i) {
            const PackedSize& one = layer.sizes[i];
            const int width = i == 0 ? first[0].width : std::max(first[i - 1].width / 2, 1), height = i == 0 ? first[0].height : std::max(first[i - 1].height / 2, 1);
            if (one.width != width || one.height != height || width < 1 || height < 1 || width > kMostTextureEdge || height > kMostTextureEdge || one.blocks.size() != packed_bytes(layer.packing, width, height)) {
                throw std::invalid_argument("a packed picture has a size that does not fit");
            }
        }
    }
    if (first.back().width != 1 || first.back().height != 1) {
        throw std::invalid_argument("a packed picture has not all of its smaller ones");
    }
}

PackedTexture packed_texture(const Image& colours, Jobs& jobs) { return {PictureKind::colours, {pack_colours(views_of(with_smaller_ones(colours)), jobs)}}; }
PackedTexture packed_texture(const Relief& relief, Jobs& jobs) { return two_layers(with_smaller_ones(relief), PictureKind::relief, 3, jobs); }
PackedTexture packed_texture(const NumberImage& numbers, Jobs& jobs, NumbersRead reads) {
    std::vector<NumberImage> sizes = with_smaller_ones(numbers);
    if (numbers.kind == NumberImage::Kind::normals) {
        for (NumberImage& one : sizes) {  // so that what nobody reads costs the encoder nothing
            for (std::size_t i = 3; i < one.rgba.size(); i += kNumbersEach) {
                one.rgba[i] = 0;
            }
        }
        return two_layers(sizes, PictureKind::normals, 3, jobs);
    }
    return {PictureKind::shares, {reads == NumbersRead::red ? pack_one_number(views_of(sizes), 0, jobs) : pack_colours(views_of(sizes), jobs, PackedFor::numbers)}};
}

std::vector<Image> unpacked_sizes(const PackedTexture& texture, Jobs& jobs) {
    must_fit(texture);
    std::vector<Image> out;
    out.reserve(texture.layers.front().sizes.size());
    for (std::size_t i = 0; i < texture.layers.front().sizes.size(); ++i) {
        out.push_back(unpacked_size(texture, i, jobs));
    }
    return out;
}

std::variant<Image, Relief, NumberImage> plain(const PackedTexture& texture) {
    must_fit(texture);
    Jobs alone(1);
    Image image = unpacked_size(texture, 0, alone);
    switch (texture.kind) {
        case PictureKind::colours: break;
        case PictureKind::relief: return Relief{image.width, image.height, std::move(image.rgba)};
        case PictureKind::shares: return NumberImage{image.width, image.height, std::move(image.rgba), NumberImage::Kind::shares};
        case PictureKind::normals:
            for (std::size_t i = 0; i < image.rgba.size(); i += kNumbersEach) {  // z follows from the other two
                constexpr float kHalf = 127.5F;
                const float x = static_cast<float>(image.rgba[i]) / kHalf - 1, y = static_cast<float>(image.rgba[i + 1]) / kHalf - 1;
                image.rgba[i + 2] = static_cast<std::uint8_t>(std::lround((std::sqrt(std::max(1 - x * x - y * y, 0.0F)) + 1) * kHalf)), image.rgba[i + 3] = 255;
            }
            return NumberImage{image.width, image.height, std::move(image.rgba), NumberImage::Kind::normals};
    }
    return image;
}

}  // namespace engine
