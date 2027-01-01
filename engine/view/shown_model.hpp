// A model from a file, kept by a painter and shown where one wants it: all its parts, with their materials and pictures.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/platform/painter.hpp"
#include "engine/view/shape_file.hpp"

namespace engine {

enum class Throws : std::uint8_t {
    shadow,       // as everything does
    nothing,      // it is in the picture only: a simpler model at the same place has its shadow
    only_shadow,  // and that is this one
};

class ShownModel {
public:
    ShownModel(Painter& painter, const ShapeModel& model);  // afterwards nobody needs `model` any more
    ~ShownModel();
    ShownModel(const ShownModel&) = delete;
    ShownModel& operator=(const ShownModel&) = delete;

    // Adds it to what goes to Painter::place_shapes(), once for each place, all in as many calls as it has parts. `out` points into this, so it has
    // to be used before the next show() and while this lives. `who`: whose each place is, see ShapeGroup::who, or nothing.
    // `bones`: of a model with bones, see ShapeGroup::bones.
    void show(std::span<const Placement> places, std::vector<ShapeGroup>& out, std::span<const std::uint64_t> who = {}, std::span<const Placement> bones = {}, Throws throws = Throws::shadow);

    // After show(): each place wears its own surface, if it has one, wherever the model has the material of this name. So a crowd has shirts of many colours.
    void dress(std::string_view material, std::span<const std::optional<Surface>> each);

    Vec3 low() const { return low_; }  // the box round all of it, in metres; it is empty if low().x > high().x
    Vec3 high() const { return high_; }

private:
    struct Part {
        std::string material;
        ShapeHandle shape{};
        TextureHandle picture{}, relief{};
        Surface surface;
        std::vector<ShapeThing> things;
    };
    void forget();
    Painter& painter_;
    std::vector<Part> parts_;
    std::vector<TextureHandle> pictures_, reliefs_;
    Vec3 low_{1e9F, 1e9F, 1e9F}, high_{-1e9F, -1e9F, -1e9F};
};

}  // namespace engine
