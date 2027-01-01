// Which of a shape's levels each thing gets, see view/shape_levels.hpp. The eye's are chosen once for a picture, for its depth and its colours have to be of the same triangles; those of a shadow
// map where it is drawn, by what one of its texels covers there.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

#include "engine/card/shapes.hpp"

namespace engine {

namespace {

// How far the nearest place of it is, and never nothing: with the eye inside of a thing it is as it was made.
float nearest(const Caster& ball, Vec3 from = {}) {
    const Vec3 way = ball.middle - from;
    return std::max(std::sqrt(dot(way, way)) - ball.radius, 0.0F);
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
    constexpr float kReach = 1.5F;  // of what bends: a hand may be so much farther out than where it was modelled
    picked_.resize(many);
    for (std::uint32_t i = 0; i < many; ++i) {
        const float size = largest(group.things[i].at);
        Picked& one = picked_[i];
        one = {.whole = {{.middle = group.things[i].at.put(shape.whole.middle), .radius = shape.whole.radius * size * (bent ? kReach : 1)}, size}, .level = 0, .thing = i};
        const Chosen key{.who = known ? group.who[i] : 0, .kind = group.kind_of(i), .level = 0};
        const auto was = known ? std::ranges::lower_bound(chosen_before_, key) : chosen_before_.end();
        const std::uint32_t before = was != chosen_before_.end() && was->who == key.who && was->kind == key.kind ? was->level : 0;
        one.level = static_cast<std::uint8_t>(size > 0 ? level_for(shape.levels, metres_for_each_ * nearest(one.whole.ball) / size, before) : 0);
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
        return full ? 0 : level_for_shadow(shape.levels, allowed(wholes[thing].ball) / wholes[thing].size);
    };
}

ShapesInView::Allowed ShapesInView::allowed_around(Vec3 from) {
    constexpr float kTexel = std::numbers::pi_v<float> / 2 / 256;  // as an angle: a side of Surroundings has so many
    return [from](const Caster& ball) { return kTexel * nearest(ball, from); };
}

ShapesInView::Allowed ShapesInView::allowed_of_lamp(Vec3 from, float texel) {
    return [from, texel](const Caster& ball) { return kOfATexel * texel * nearest(ball, from); };
}

}  // namespace engine
