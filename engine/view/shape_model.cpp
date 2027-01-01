// What a ShapeModel in memory may say, and what its materials come to for whoever draws them. Its file is in shape_file.cpp.
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "engine/view/shape_file.hpp"

namespace engine {

namespace {

// Throws if something in it does not fit. `what`: whose they are, for the user.
class Fits {
public:
    Fits(const ShapeModel& model, std::string what) : model_(model), what_(std::move(what)) {}

    void number(bool good) const {
        if (!good) {
            throw std::invalid_argument(what_ + " has a number out of its bounds");
        }
    }
    void share(float value) const { number(value >= 0 && value <= 1); }  // false for what is no number
    void light(float value) const { number(value >= 0 && value <= 1e6F); }
    void light(const std::array<float, 3>& all) const {
        for (const float one : all) {
            light(one);
        }
    }
    void finite(float value) const { number(std::isfinite(value)); }
    void finite(Vec3 value) const { finite(value.x), finite(value.y), finite(value.z); }

    void picture(std::uint32_t which, std::size_t many, std::string_view kind = "picture") const {
        if (which != kNoPicture && which >= many) {
            throw std::invalid_argument(what_ + " wants a " + std::string(kind) + " that is not there");
        }
    }
    void on_screen(const PictureUse<ShapePicture>& use) const {
        place(use);
        picture(use.picture.number, model_.pictures.size());
    }
    void of_kind(const PictureUse<ShapePicture>& use, NumberImage::Kind kind) const {
        place(use);
        picture(use.picture.number, model_.numbers.size());
        if (use.picture.number != kNoPicture && model_.numbers[use.picture.number].kind != kind) {
            throw std::invalid_argument(what_ + " wants a picture of numbers that are of another kind");
        }
    }

private:
    void place(const PictureUse<ShapePicture>& use) const {
        for (const float one : use.moved) {
            finite(one);
        }
        number(use.set <= 1 && use.across <= PictureEdge::ends && use.down <= PictureEdge::ends);
    }
    const ShapeModel& model_;
    std::string what_;
};

void must_fit(const SurfaceMaps<ShapePicture>& maps, const Fits& fits) {
    using Kind = NumberImage::Kind;
    fits.on_screen(maps.colour), fits.on_screen(maps.glow);
    fits.of_kind(maps.normals, Kind::normals), fits.of_kind(maps.rough_metal, Kind::shares), fits.of_kind(maps.shade, Kind::shares);
    for (const float one : {maps.rough, maps.metal, maps.shade_strength, maps.opacity, maps.cut_at, maps.specular}) {
        fits.share(one);
    }
    fits.light(maps.glows), fits.light(maps.specular_colour), fits.light(maps.ior);
    fits.finite(maps.normal_scale);
    fits.number(maps.ior >= 1 && maps.alpha <= SurfaceAlpha::mixed);
}
void must_fit(const ShapeOriginal& original, const Fits& fits) {
    using Kind = NumberImage::Kind;
    fits.light(original.colour), fits.share(original.through), fits.finite(original.varnish_normal_scale);
    for (const PictureUse<ShapePicture>* const use : {&original.through_where, &original.varnish, &original.varnish_rough, &original.specular}) {
        fits.of_kind(*use, Kind::shares);
    }
    fits.of_kind(original.varnish_normals, Kind::normals), fits.on_screen(original.specular_colour);
}

}  // namespace

void must_fit(const ShapeModel& model) {
    for (const Image& picture : model.pictures) {
        must_fit(picture);
    }
    for (const Relief& relief : model.reliefs) {
        must_fit(relief);
    }
    for (const NumberImage& numbers : model.numbers) {
        must_fit(numbers.width, numbers.height, numbers.rgba.size());
        if (numbers.kind > NumberImage::Kind::normals) {
            throw std::invalid_argument("a picture has numbers of a kind that there is not");
        }
    }
    for (const ShapeMaterial& m : model.materials) {
        const Fits fits(model, "the material '" + m.name + "'");
        fits.light(m.colour), fits.light(m.glows);
        for (const float one : {m.metal, m.rough, m.clear, m.varnish, m.varnish_rough, m.holes}) {
            fits.share(one);
        }
        fits.picture(m.picture, model.pictures.size()), fits.picture(m.relief, model.reliefs.size(), "relief");
        if (m.maps) {
            must_fit(*m.maps, fits);
        }
        if (m.original) {
            must_fit(*m.original, fits);
        }
    }
    for (const ShapeLamp& lamp : model.lamps) {
        const Fits fits(model, "the lamp '" + lamp.name + "'");
        fits.light(lamp.colour), fits.finite(lamp.at), fits.finite(lamp.way);
        for (const float one : {lamp.strength, lamp.range, lamp.inner, lamp.outer}) {
            fits.number(one >= 0 && std::isfinite(one));
        }
        fits.number(lamp.kind <= ShapeLamp::Kind::spot);
    }
    for (const ShapePart& part : model.parts) {
        if (part.material >= model.materials.size()) {
            throw std::invalid_argument("a part of a model has no material");
        }
        must_fit(part.shape);
        for (std::uint64_t least = 0; const ShapePart::Before& one : part.before) {
            if (one.corner < least || one.corner >= part.shape.corners.size() || !std::ranges::all_of(one.along, [](float number) { return std::isfinite(number); })) {
                throw std::invalid_argument("a part of a model says how a corner was that is not there, or was nowhere");
            }
            least = std::uint64_t{one.corner} + 1;
        }
        if (part.shape.skin.empty() == !model.skeleton.bones.empty() && !part.shape.corners.empty()) {
            throw std::invalid_argument("a part of a model has a skin and no bones, or bones and no skin");
        }
        for (const SkinCorner& corner : part.shape.skin) {
            if (std::ranges::any_of(corner.bones, [&](std::uint8_t bone) { return bone >= model.skeleton.bones.size(); })) {
                throw std::invalid_argument("a skin follows a bone that is not there");
            }
        }
    }
    must_fit_nodes(model);
    must_fit(model.skeleton);
    for (const Clip& clip : model.clips) {
        if (clip.bones() != model.skeleton.bones.size()) {
            throw std::invalid_argument("the movement '" + clip.name() + "' does not fit the skeleton");
        }
    }
}

Surface surface_of(const ShapeMaterial& m) {
    return {.red = m.colour[0], .green = m.colour[1], .blue = m.colour[2], .rough = m.rough, .shines = m.glows, .metal = m.metal, .clear = m.clear, .varnish = m.varnish, .varnish_rough = m.varnish_rough, .holes = m.holes};
}

Shape without_maps(const ShapePart& part) {
    Shape out = part.shape;
    std::ranges::for_each(part.before, [&](const ShapePart::Before& one) { out.corners[one.corner].along = one.along; });
    return out;
}

void let_through(Surface& s, float through) {
    s.clear = std::clamp(through * ((s.red + s.green + s.blue) / 3), 0.0F, 1.0F);  // for each colour the same. What is no number stays so, and must_fit() refuses it
    for (float* const one : {&s.red, &s.green, &s.blue}) {  // the painter throws colour * (1 - clear) back, and only what did not go through may come back: see glTF's rule
        *one = s.clear < 1 ? *one * (1 - through) / (1 - s.clear) : 0;
    }
}

Surface surface_beside_maps(const ShapeMaterial& m) {
    Surface out = surface_of(m);
    if (m.original) {
        out.red = m.original->colour[0], out.green = m.original->colour[1], out.blue = m.original->colour[2];
        let_through(out, m.original->through);
    }
    return out;
}

}  // namespace engine
