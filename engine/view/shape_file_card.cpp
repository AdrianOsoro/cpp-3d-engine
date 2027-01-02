// Packed pictures in a file: how many, and then for each
//   u8 of which list it is (ShapeModel's pictures, reliefs, numbers), u32 its place there, u8 its PictureKind, u8 how many layers, and for each of these
//     u8 its Packing, u32 width and u32 height, and the blocks of all sizes from that one down to a single point.
// Simpler levels of a part: six numbers f32, the middle of the box round the thing and half of each of its edges, u32 how many levels there are, and for each
//   u32 how many numbers of corners, f32 its error and f32 that for the eye, and those numbers, u32 each.
#include "engine/view/shape_file_card.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <utility>

namespace engine {

namespace {

constexpr std::size_t kLists = 3;
template <typename Model>
auto lists_of(Model& model) { return std::array{&model.packed_pictures, &model.packed_reliefs, &model.packed_numbers}; }

[[noreturn]] void refuse() { throw std::runtime_error("a packed picture is of no kind that this program knows, or too large, or there twice"); }

PackedPicture take_layer(ByteReader& from) {
    PackedPicture out{.packing = static_cast<Packing>(from.number<std::uint8_t>()), .sizes = {}};
    auto width = from.number<std::uint32_t>(), height = from.number<std::uint32_t>();
    if (out.packing > Packing::one_number || width == 0 || height == 0 || width > kMostTextureEdge || height > kMostTextureEdge) {
        refuse();
    }
    for (bool last = false; !last; width = std::max(width / 2, 1U), height = std::max(height / 2, 1U)) {
        last = width == 1 && height == 1;
        const ByteView blocks = from.bytes(packed_bytes(out.packing, static_cast<int>(width), static_cast<int>(height)));
        out.sizes.push_back({static_cast<int>(width), static_cast<int>(height), {blocks.begin(), blocks.end()}});
    }
    return out;
}

void put(ByteWriter& to, float value) { to.number(std::bit_cast<std::uint32_t>(value)); }
float take_float(ByteReader& from) { return std::bit_cast<float>(from.number<std::uint32_t>()); }

}  // namespace

bool has_packed_pictures(const ShapeModel& model) {
    return std::ranges::any_of(lists_of(model), [](const std::vector<PackedTexture>* list) { return !std::ranges::all_of(*list, &PackedTexture::empty); });
}

void put_packed_pictures(ByteWriter& to, const ShapeModel& model) {
    std::size_t many = 0;
    for (const std::vector<PackedTexture>* const list : lists_of(model)) {
        many += static_cast<std::size_t>(std::ranges::count_if(*list, [](const PackedTexture& one) { return !one.empty(); }));
    }
    to.number(static_cast<std::uint32_t>(many));
    std::uint8_t which = 0;
    for (const std::vector<PackedTexture>* const list : lists_of(model)) {
        for (std::uint32_t i = 0; i < list->size(); ++i) {
            const PackedTexture& one = (*list)[i];
            if (one.empty()) {
                continue;
            }
            to.number(which), to.number(i), to.number(static_cast<std::uint8_t>(one.kind)), to.number(static_cast<std::uint8_t>(one.layers.size()));
            for (const PackedPicture& layer : one.layers) {
                to.number(static_cast<std::uint8_t>(layer.packing)), to.number(static_cast<std::uint32_t>(one.width())), to.number(static_cast<std::uint32_t>(one.height()));
                std::ranges::for_each(layer.sizes, [&](const PackedSize& size) { to.bytes(size.blocks); });
            }
        }
        ++which;
    }
}

void take_packed_pictures(ByteReader& from, ShapeModel& model) {
    model.packed_pictures.resize(model.pictures.size()), model.packed_reliefs.resize(model.reliefs.size()), model.packed_numbers.resize(model.numbers.size());
    for (auto many = from.number<std::uint32_t>(); many > 0; --many) {
        const auto which = from.number<std::uint8_t>();
        const auto at = from.number<std::uint32_t>();
        if (which >= kLists || at >= lists_of(model)[which]->size() || !(*lists_of(model)[which])[at].empty()) {
            refuse();
        }
        PackedTexture& one = (*lists_of(model)[which])[at];
        one.kind = static_cast<PictureKind>(from.number<std::uint8_t>());
        for (auto layers = from.number<std::uint8_t>(); layers > 0; --layers) {
            one.layers.push_back(take_layer(from));
        }
    }
}

void put_levels(ByteWriter& to, const ShapeLevels& levels) {
    put(to, levels.middle.x), put(to, levels.middle.y), put(to, levels.middle.z), put(to, levels.half.x), put(to, levels.half.y), put(to, levels.half.z);
    to.number(static_cast<std::uint32_t>(levels.levels.size()));
    for (const ShapeLevel& one : levels.levels) {
        to.number(one.count), put(to, one.error), put(to, one.seen);
        std::ranges::for_each(std::span(levels.triangles).subspan(one.first, one.count), [&](std::uint32_t corner) { to.number(corner); });
    }
}

void take_levels(ByteReader& from, ShapeLevels& levels) {
    for (float* const one : {&levels.middle.x, &levels.middle.y, &levels.middle.z, &levels.half.x, &levels.half.y, &levels.half.z}) {
        *one = take_float(from);
    }
    for (auto many = from.number<std::uint32_t>(); many > 0; --many) {
        ShapeLevel& one = levels.levels.emplace_back();
        one.first = static_cast<std::uint32_t>(levels.triangles.size()), one.count = from.number<std::uint32_t>(), one.error = take_float(from), one.seen = take_float(from);
        if (levels.levels.size() > kMostLevels || one.count > from.left() / sizeof(std::uint32_t)) {
            throw std::runtime_error("the simpler levels of a part are more than there can be");
        }
        for (std::uint32_t i = 0; i < one.count; ++i) {
            levels.triangles.push_back(from.number<std::uint32_t>());
        }
    }
}

}  // namespace engine
