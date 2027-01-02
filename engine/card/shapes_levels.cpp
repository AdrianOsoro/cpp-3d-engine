// Which of a shape's levels each thing gets, see view/shape_levels.hpp. The eye's are chosen once for a picture, for its depth and its colours have to be of the same triangles; those of a shadow
// map where it is drawn, by what one of its texels covers there.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <span>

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

struct Modelled {  // the box round a thing before it is put anywhere
    Vec3 middle, half;
    float size = 1;  // it is so many times as large as it was modelled
};

// Where its bones have put it. A corner lies between where each of its bones would put it, so within the box round all that its bones make of the whole. Skins::around() is closer, but each part of a
// thing follows other bones, and all parts have to get the same level.
Modelled bent_by(std::span<const Placement> bones, const Modelled& box) {
    Vec3 low{1e30F, 1e30F, 1e30F}, high = low * -1;
    Modelled out{.middle = {}, .half = {}, .size = 0};
    for (const Placement& bone : bones) {
        const Vec3 at = bone.put(box.middle), h = box.half;
        const auto& m = bone.m;
        const Vec3 half{std::abs(m[0]) * h.x + std::abs(m[1]) * h.y + std::abs(m[2]) * h.z, std::abs(m[4]) * h.x + std::abs(m[5]) * h.y + std::abs(m[6]) * h.z, std::abs(m[8]) * h.x + std::abs(m[9]) * h.y + std::abs(m[10]) * h.z};
        low = {std::min(low.x, at.x - half.x), std::min(low.y, at.y - half.y), std::min(low.z, at.z - half.z)};
        high = {std::max(high.x, at.x + half.x), std::max(high.y, at.y + half.y), std::max(high.z, at.z + half.z)};
        out.size = std::max(out.size, largest(bone));
    }
    out.middle = (low + high) * 0.5F, out.half = (high - low) * 0.5F;
    return out;
}

ShapesInView::Whole box_of(const Placement& at, const Modelled& box) {
    ShapesInView::Whole out{.middle = at.put(box.middle), .ways = {}, .half = {}, .size = largest(at) * box.size};
    std::array<float, 3> sizes{};
    for (std::size_t edge = 0; edge < 3; ++edge) {
        const Vec3 way{at.m[edge], at.m[4 + edge], at.m[8 + edge]};
        sizes[edge] = std::sqrt(dot(way, way));
        out.ways[edge] = sizes[edge] > 0 ? way * (1 / sizes[edge]) : Vec3{};
    }
    out.half = {box.half.x * sizes[0], box.half.y * sizes[1], box.half.z * sizes[2]};
    return out;
}

// Away from the middle of the picture the same metres, as far away, are more pixels: 1 and the square of how far aside it is, where 1 ahead is 1. This is the most of any place of the box that is seen.
float stretched(const ShapesInView::Whole& whole, const Camera& camera) {
    const float most = camera.half_width * camera.half_width + camera.half_height * camera.half_height;
    float aside = 0;
    for (unsigned i = 0; i < 8; ++i) {  // what is farthest aside is a corner
        Vec3 at = whole.middle;
        at = at + whole.ways[0] * ((i & 1U) != 0 ? whole.half.x : -whole.half.x) + whole.ways[1] * ((i & 2U) != 0 ? whole.half.y : -whole.half.y) + whole.ways[2] * ((i & 4U) != 0 ? whole.half.z : -whole.half.z);
        const float ahead = dot(at, camera.forward), right = dot(at, camera.right), up = dot(at, camera.up), square = right * right + up * up;
        if (ahead <= 0 || square >= most * ahead * ahead) {
            return 1 + most;
        }
        aside = std::max(aside, square / (ahead * ahead));
    }
    return 1 + aside;
}

}  // namespace

void ShapesInView::allow(float pixels, int height, bool shown) {
    allowed_pixels_ = pixels, height_ = static_cast<float>(height), levels_shown_ = shown;
}

// What was chosen before counts even if nothing else of that picture does: a thing has to keep its level while an eye sways, with and without smoothing over time.
void ShapesInView::begin_levels() {
    std::swap(chosen_, chosen_before_);
    chosen_.clear();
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
    const Modelled box{.middle = shape.middle, .half = shape.half};
    const std::size_t each = group.bones.size() / many;
    picked_.resize(many);
    for (std::uint32_t i = 0; i < many; ++i) {
        Picked& one = picked_[i];
        one = {.whole = box_of(group.things[i].at, bent ? bent_by(group.bones.subspan(i * each, each), box) : box), .level = 0, .thing = i};
        const Chosen key{.who = known ? group.who[i] : 0, .kind = group.kind_of(i), .level = 0};
        const auto was = known ? std::ranges::lower_bound(chosen_before_, key) : chosen_before_.end();
        const std::uint32_t before = was != chosen_before_.end() && was->who == key.who && was->kind == key.kind ? was->level : 0;
        one.level = static_cast<std::uint8_t>(one.whole.size > 0 ? level_for(shape.levels, metres_for_each_ * nearest(one.whole) / stretched(one.whole, camera_) / one.whole.size, before) : 0);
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
