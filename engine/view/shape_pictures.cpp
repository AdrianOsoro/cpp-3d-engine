// The pictures of a ShapeModel: packing them, and whether they fit.
#include <algorithm>
#include <stdexcept>
#include <utility>

#include "engine/view/shape_file.hpp"

namespace engine {

namespace {

constexpr int kSmallest = 64;  // points. A picture of fewer may be one plain colour, which should stay exactly that, and weighs nothing

const PackedTexture* packed_one(const std::vector<PackedTexture>& list, std::size_t number) { return number < list.size() && !list[number].empty() ? &list[number] : nullptr; }

template <typename Kind>
void must_fit_lists(const std::vector<Kind>& plain, const std::vector<PackedTexture>& packed, const auto& is_kind, const auto& fits) {
    if (!packed.empty() && packed.size() != plain.size()) {
        throw std::invalid_argument("a model has packed pictures that are none of its pictures");
    }
    for (std::size_t i = 0; i < plain.size(); ++i) {
        const PackedTexture* const one = packed_one(packed, i);
        if (one == nullptr) {
            fits(plain[i]);
            continue;
        }
        must_fit(*one);
        if (!is_kind(plain[i], one->kind) || plain[i].width != 0 || plain[i].height != 0) {
            throw std::invalid_argument("a picture of a model is packed as another kind, or there twice");
        }
    }
}

// Whether all that anybody reads of these numbers is how shaded a surface is: red alone.
bool is_shade_alone(const ShapeModel& model, std::uint32_t number) {
    const auto is = [&](const PictureUse<ShapePicture>& use) { return use.picture.number == number; };
    bool shades = false;
    for (const ShapeMaterial& one : model.materials) {
        if ((one.maps && (is(one.maps->rough_metal) || is(one.maps->normals))) ||
            (one.original && (is(one.original->through_where) || is(one.original->varnish) || is(one.original->varnish_rough) || is(one.original->varnish_normals) || is(one.original->specular)))) {
            return false;
        }
        shades = shades || (one.maps && is(one.maps->shade));
    }
    return shades;
}

template <typename Kind>
void pack_all(std::vector<Kind>& plain, std::vector<PackedTexture>& packed, const auto& pack) {
    packed.resize(plain.size());
    for (std::uint32_t i = 0; i < plain.size(); ++i) {
        if (packed[i].empty() && plain[i].width * plain[i].height >= kSmallest) {
            packed[i] = pack(plain[i], i);
            Kind empty{};
            if constexpr (requires { empty.kind; }) {
                empty.kind = plain[i].kind;
            }
            plain[i] = std::move(empty);
        }
    }
}

}  // namespace

void must_fit_pictures(const ShapeModel& model) {
    must_fit_lists(model.pictures, model.packed_pictures, [](const Image&, PictureKind kind) { return kind == PictureKind::colours; }, [](const Image& one) { must_fit(one); });
    must_fit_lists(model.reliefs, model.packed_reliefs, [](const Relief&, PictureKind kind) { return kind == PictureKind::relief; }, [](const Relief& one) { must_fit(one); });
    must_fit_lists(
        model.numbers, model.packed_numbers, [](const NumberImage& one, PictureKind kind) { return kind == (one.kind == NumberImage::Kind::normals ? PictureKind::normals : PictureKind::shares); },
        [](const NumberImage& one) {
            must_fit(one);
            if (one.kind > NumberImage::Kind::normals) {
                throw std::invalid_argument("a picture has numbers of a kind that there is not");
            }
        });
}

void pack_pictures(ShapeModel& model, Jobs& jobs) {
    pack_all(model.pictures, model.packed_pictures, [&](const Image& one, std::uint32_t) { return packed_texture(one, jobs); });
    pack_all(model.reliefs, model.packed_reliefs, [&](const Relief& one, std::uint32_t) { return packed_texture(one, jobs); });
    pack_all(model.numbers, model.packed_numbers, [&](const NumberImage& one, std::uint32_t i) { return packed_texture(one, jobs, is_shade_alone(model, i) ? NumbersRead::red : NumbersRead::all); });
}

}  // namespace engine
