// Packed pictures in a file: how many, and then for each
//   u8 of which list it is (ShapeModel's pictures, reliefs, numbers), u32 its place there, u8 its PictureKind, u8 how many layers, and for each of these
//     u8 its Packing, u32 width and u32 height, and the blocks of all sizes from that one down to a single point.
#include "engine/view/shape_file_card.hpp"

#include <algorithm>
#include <array>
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

}  // namespace engine
