#include "engine/tools/smooth_street/one_piece.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <utility>

#include "engine/base/jobs.hpp"
#include "engine/view/number_image.hpp"
#include "engine/view/packed_texture.hpp"

namespace street {

namespace {

constexpr int kFlatEdge = 4;

std::array<float, 2> place_of(const engine::Shape& shape, std::size_t corner, const engine::PictureUse<engine::ShapePicture>& use) {
    const std::array<float, 2> at = use.set == 1 && !shape.extra.empty() ? shape.extra[corner].texture : shape.corners[corner].texture;
    const auto& m = use.moved;
    return {m[0] * at[0] + m[1] * at[1] + m[2], m[3] * at[0] + m[4] * at[1] + m[5]};
}
bool stays_within(const Patch& patch) {
    constexpr float kOver = 0.02F;
    for (std::size_t i = 0; i < patch.shape->corners.size(); ++i) {
        const auto [right, down] = place_of(*patch.shape, i, patch.places);
        if (std::min(right, down) < -kOver || std::max(right, down) > 1 + kOver) {
            return false;
        }
    }
    return true;
}

// Every second bit of a number: the squares lie along a curve that fills larger squares one after another, so those of falling size leave no gap.
int every_second(std::uint32_t number) {
    int out = 0;
    for (unsigned bit = 0; bit < 16; ++bit) {
        out |= static_cast<int>(number >> (2 * bit) & 1U) << bit;
    }
    return out;
}

void lay_out(OnePiece& to) {
    std::vector<std::size_t> order(to.squares.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) { return to.squares[a].edge > to.squares[b].edge; });
    std::uint32_t next = 0;
    for (const std::size_t i : order) {
        Square& one = to.squares[i];
        one.x = every_second(next), one.y = every_second(next >> 1U);
        next += static_cast<std::uint32_t>(one.edge) * static_cast<std::uint32_t>(one.edge);
        to.edge = std::max({to.edge, one.x + one.edge, one.y + one.edge});
    }
    to.edge = static_cast<int>(std::bit_ceil(static_cast<unsigned>(to.edge)));
}

void join_levels(OnePiece& to, std::span<const Patch> patches) {
    const auto first = std::ranges::find_if(patches, [](const Patch& one) { return one.levels != nullptr && !one.levels->empty(); });
    if (first == patches.end()) {
        return;
    }
    const engine::ShapeLevels& like = *first->levels;
    if (std::ranges::any_of(patches, [&](const Patch& one) { return one.levels != nullptr && !one.levels->empty() && one.levels->levels.size() != like.levels.size(); })) {
        return;
    }
    to.levels.middle = like.middle, to.levels.half = like.half;
    for (std::size_t level = 0; level < like.levels.size(); ++level) {
        engine::ShapeLevel& out = to.levels.levels.emplace_back(like.levels[level]);
        out.first = static_cast<std::uint32_t>(to.levels.triangles.size());
        std::uint32_t corner = 0;
        for (const Patch& one : patches) {
            const bool own = one.levels != nullptr && !one.levels->empty();
            const std::span<const std::uint32_t> some = own ? std::span(one.levels->triangles).subspan(one.levels->levels[level].first, one.levels->levels[level].count) : std::span(one.shape->triangles);
            std::ranges::transform(some, std::back_inserter(to.levels.triangles), [&](std::uint32_t at) { return at + corner; });
            corner += static_cast<std::uint32_t>(one.shape->corners.size());
        }
        out.count = static_cast<std::uint32_t>(to.levels.triangles.size()) - out.first;
    }
}

engine::Image at_most(const engine::PackedTexture& packed, int edge) {
    engine::PackedTexture small{.kind = packed.kind, .layers = {packed.layers.front()}};
    auto& sizes = small.layers.front().sizes;
    const auto fits = std::ranges::find_if(sizes, [&](const auto& one) { return std::max(one.width, one.height) <= edge; });
    sizes.erase(sizes.begin(), fits);
    engine::Jobs alone(1);
    return engine::unpacked_sizes(small, alone).front();
}

// The point of a picture that lies in the middle of point x, y of a square.
const std::uint8_t* point_at(const engine::Image& image, int x, int y, int edge) {
    const int right = std::min(x * image.width / edge, image.width - 1), down = std::min(y * image.height / edge, image.height - 1);
    return &image.rgba[static_cast<std::size_t>(down * image.width + right) * 4];
}
std::uint8_t* point_of(std::vector<std::uint8_t>& rgba, int width, int x, int y) { return &rgba[static_cast<std::size_t>(y * width + x) * 4]; }
std::array<float, 3> mean_of_solid(const engine::Image& picture) {
    std::array<float, 3> sum{};
    float all = 1e-6F;
    for (std::size_t i = 0; i + 3 < picture.rgba.size(); i += 4) {
        const float share = static_cast<float>(picture.rgba[i + 3]) / 255;
        all += share;
        for (std::size_t k = 0; k < 3; ++k) {
            sum[k] += share * engine::light_of(picture.rgba[i + k]);
        }
    }
    return {sum[0] / all, sum[1] / all, sum[2] / all};
}
std::uint8_t byte_of(float share) { return static_cast<std::uint8_t>(std::lround(std::clamp(share, 0.0F, 1.0F) * 255)); }

}  // namespace

OnePiece in_one_piece(std::span<const Patch> patches) {
    OnePiece out;
    for (const Patch& one : patches) {
        if (one.edge != 0 && !std::has_single_bit(static_cast<unsigned>(one.edge))) {
            throw std::invalid_argument("the edge of a square is no power of two");
        }
        const bool flat = one.edge == 0 || !stays_within(one);
        out.squares.push_back({.edge = flat ? kFlatEdge : one.edge, .flat = flat});
    }
    lay_out(out);
    const auto whole = static_cast<float>(out.edge);
    for (std::size_t i = 0; i < patches.size(); ++i) {
        const engine::Shape& from = *patches[i].shape;
        const Square& square = out.squares[i];
        const auto before = static_cast<std::uint32_t>(out.shape.corners.size());
        for (std::size_t k = 0; k < from.corners.size(); ++k) {
            engine::ShapeCorner corner = from.corners[k];
            std::array<float, 2> at{0.5F, 0.5F};
            if (!square.flat) {
                at = place_of(from, k, patches[i].places);
            }
            // Half a point from its edge, so that the next one's colours stay out.
            const auto put = [&](int start, float part) { return (static_cast<float>(start) + 0.5F + std::clamp(part, 0.0F, 1.0F) * static_cast<float>(square.edge - 1)) / whole; };
            corner.texture = {put(square.x, at[0]), put(square.y, at[1])};
            out.shape.corners.push_back(corner);
        }
        std::ranges::transform(from.triangles, std::back_inserter(out.shape.triangles), [&](std::uint32_t at) { return at + before; });
        out.shape.skin.insert(out.shape.skin.end(), from.skin.begin(), from.skin.end());
    }
    join_levels(out, patches);
    return out;
}

engine::Image small_picture(const engine::ShapeModel& model, engine::ShapePicture which, int edge) {
    if (which.number < model.packed_pictures.size() && !model.packed_pictures[which.number].empty()) {
        return at_most(model.packed_pictures[which.number], edge);
    }
    if (which.number >= model.pictures.size() || model.pictures[which.number].rgba.empty()) {
        return {};
    }
    std::vector<engine::Image> all = engine::with_smaller_ones(model.pictures[which.number]);
    return std::move(*std::ranges::find_if(all, [&](const engine::Image& one) { return std::max(one.width, one.height) <= edge; }));
}
engine::Image small_numbers(const engine::ShapeModel& model, engine::ShapePicture which, int edge) {
    if (which.number < model.packed_numbers.size() && !model.packed_numbers[which.number].empty()) {
        return at_most(model.packed_numbers[which.number], edge);
    }
    if (which.number >= model.numbers.size() || model.numbers[which.number].rgba.empty()) {
        return {};
    }
    std::vector<engine::NumberImage> all = engine::with_smaller_ones(model.numbers[which.number]);
    const auto found = std::ranges::find_if(all, [&](const engine::NumberImage& one) { return std::max(one.width, one.height) <= edge; });
    return {found->width, found->height, std::move(found->rgba)};
}

void paint(engine::Image& onto, const Square& square, const engine::Image& picture, std::array<float, 3> by, bool holes) {
    const bool empty = picture.rgba.empty();
    // Between the hairs of a picture any colour may stand, and smaller ones mix it in.
    const std::array<float, 3> solid = holes && !empty ? mean_of_solid(picture) : std::array<float, 3>{};
    const std::array<float, 3> mean = empty ? std::array{1.0F, 1.0F, 1.0F} : engine::mean_light(picture);
    for (int y = 0; y < square.edge; ++y) {
        for (int x = 0; x < square.edge; ++x) {
            std::uint8_t* const to = point_of(onto.rgba, onto.width, square.x + x, square.y + y);
            const std::uint8_t* const from = empty || square.flat ? nullptr : point_at(picture, x, y, square.edge);
            for (std::size_t k = 0; k < 3; ++k) {
                const float share = holes && from != nullptr ? static_cast<float>(from[3]) / 255 : 1;
                to[k] = engine::screen_of(std::min((from == nullptr ? mean[k] : std::lerp(solid[k], engine::light_of(from[k]), share)) * by[k], 1.0F));
            }
            to[3] = holes && from != nullptr ? from[3] : 255;
        }
    }
}
void paint_numbers(engine::NumberImage& onto, const Square& square, const engine::Image& numbers, std::array<float, 3> by) {
    const bool empty = numbers.rgba.empty();
    std::array<float, 3> mean{1, 1, 1};
    if (!empty && square.flat) {
        mean = {};
        for (std::size_t i = 0; i < numbers.rgba.size(); ++i) {
            if (i % 4 < 3) {
                mean[i % 4] += static_cast<float>(numbers.rgba[i]) / 255 / static_cast<float>(numbers.rgba.size() / 4);
            }
        }
    }
    for (int y = 0; y < square.edge; ++y) {
        for (int x = 0; x < square.edge; ++x) {
            std::uint8_t* const to = point_of(onto.rgba, onto.width, square.x + x, square.y + y);
            const std::uint8_t* const from = empty || square.flat ? nullptr : point_at(numbers, x, y, square.edge);
            for (std::size_t k = 0; k < 3; ++k) {
                to[k] = byte_of((from == nullptr ? mean[k] : static_cast<float>(from[k]) / 255) * by[k]);
            }
            to[3] = 255;
        }
    }
}

}  // namespace street
