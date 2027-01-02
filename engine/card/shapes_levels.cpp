// Which of a shape's levels each thing gets, see view/shape_levels.hpp. The eye's are chosen once for a picture, for its depth and its colours have to be of the same triangles; those of a shadow
// map where it is drawn, by what one of its texels covers there.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

#include "engine/card/shapes.hpp"

namespace engine {

namespace {

// How far the nearest place of its box is. From inside of it: 0, and it is drawn as it was made.
float nearest(const ShapesInView::Whole& whole, Vec3 from = {}) {
    const Vec3 way = from - whole.middle;
    const auto beyond = [&](std::size_t edge, float half) { return std::max(std::abs(dot(way, whole.ways[edge])) - half, 0.0F); };
    const Vec3 out{beyond(0, whole.half.x), beyond(1, whole.half.y), beyond(2, whole.half.z)};
    return std::sqrt(dot(out, out));
}

// `more`: so many times as large as it was modelled, for what bends: a hand may be so much farther out.
ShapesInView::Whole box_of(const Placement& at, Vec3 middle, Vec3 half, float more) {
    ShapesInView::Whole out{.middle = at.put(middle), .ways = {}, .half = {}, .size = largest(at)};
    std::array<float, 3> sizes{};
    for (std::size_t edge = 0; edge < 3; ++edge) {
        const Vec3 way{at.m[edge], at.m[4 + edge], at.m[8 + edge]};
        sizes[edge] = std::sqrt(dot(way, way));
        out.ways[edge] = sizes[edge] > 0 ? way * (1 / sizes[edge]) : Vec3{};
    }
    out.half = Vec3{half.x * sizes[0], half.y * sizes[1], half.z * sizes[2]} * more;
    return out;
}

}  // namespace

void ShapesInView::allow(float pixels, int height, bool shown) {
    allowed_pixels_ = pixels, height_ = static_cast<float>(height), levels_shown_ = shown;
}

void ShapesInView::begin_levels(bool before) {
    std::swap(chosen_, chosen_before_);
    chosen_.clear();
    if (!before) {
        chosen_before_.clear();
    }
    std::ranges::sort(chosen_before_);
    order_.clear(), levels_.clear(), wholes_.clear();
    metres_for_each_ = height_ > 0 ? allowed_pixels_ * 2 * camera_.half_height / height_ : 0;
}

// Things of the same level go in one call, so they are put one after another. `bent`: each goes alone, and its corners lie in the order in which the things came.
void ShapesInView::choose_levels(const Kept& shape, const ShapeRun& group, bool known, bool bent) {
    const std::size_t first = order_.size(), many = group.things.size();
    order_.resize(first + many), levels_.resize(first + many, 0), wholes_.resize(first + many);
    std::iota(order_.begin() + static_cast<std::ptrdiff_t>(first), order_.end(), 0U);
    if (!shape.has_levels() || allowed_pixels_ <= 0) {
        return;
    }
    constexpr float kReach = 1.5F;
    picked_.resize(many);
    for (std::uint32_t i = 0; i < many; ++i) {
        Picked& one = picked_[i];
        one = {.whole = box_of(group.things[i].at, shape.middle, shape.half, bent ? kReach : 1), .level = 0, .thing = i};
        const Chosen key{.who = known ? group.who[i] : 0, .kind = group.kind_of(i), .level = 0};
        const auto was = known ? std::ranges::lower_bound(chosen_before_, key) : chosen_before_.end();
        const std::uint32_t before = was != chosen_before_.end() && was->who == key.who && was->kind == key.kind ? was->level : 0;
        one.level = static_cast<std::uint8_t>(one.whole.size > 0 ? level_for(shape.levels, metres_for_each_ * nearest(one.whole) / one.whole.size, before) : 0);
        if (known && one.level > 0) {
            chosen_.push_back({key.who, key.kind, one.level});
        }
    }
    if (!bent) {
        std::ranges::stable_sort(picked_, {}, &Picked::level);
    }
    for (std::size_t i = 0; i < many; ++i) {
        order_[first + i] = picked_[i].thing, levels_[first + i] = picked_[i].level, wholes_[first + i] = picked_[i].whole;
    }
}

ShapesInView::LevelOf ShapesInView::levels_within(const Kept& shape, std::uint32_t first, const Allowed& allowed) const {
    return [&shape, &allowed, wholes = std::span(wholes_).subspan(first), full = !shape.has_levels() || allowed_pixels_ <= 0](std::uint32_t thing) {
        return full ? 0 : level_for_shadow(shape.levels, allowed(wholes[thing]) / wholes[thing].size);
    };
}

ShapesInView::Allowed ShapesInView::allowed_around(Vec3 from) {
    constexpr float kTexel = std::numbers::pi_v<float> / 2 / 256;  // as an angle: a side of Surroundings has so many
    return [from](const Whole& whole) { return kTexel * nearest(whole, from); };
}

ShapesInView::Allowed ShapesInView::allowed_of_lamp(Vec3 from, float texel) {
    return [from, texel](const Whole& whole) { return kOfATexel * texel * nearest(whole, from); };
}

}  // namespace engine
