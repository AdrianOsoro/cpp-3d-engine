#include "engine/tools/smooth_street/carried.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "engine/animation/skeleton.hpp"

namespace street {

namespace {

using engine::Shape;
using engine::Vec3;

constexpr float kRound = 2 * std::numbers::pi_v<float>;

class Measured {
public:
    explicit Measured(const engine::ShapeModel& figure) : figure_(figure), stood_(figure.skeleton.rest()) { stand(figure.skeleton, stood_, stood_); }

    Vec3 bone(const char* name) const { return stood_[figure_.skeleton.bone(name)].at; }
    engine::SkinCorner on(const char* name) const { return {.bones = {static_cast<std::uint8_t>(figure_.skeleton.bone(name)), 0, 0, 0}, .shares = {255, 0, 0, 0}}; }
    // How far whatever it wears reaches where `counts` says yes, by `how_far`; `none` if there is nothing.
    float farthest(const auto& counts, const auto& how_far, float none) const {
        float out = none;
        bool found = false;
        for (const engine::ShapePart& part : figure_.parts) {
            for (const engine::ShapeCorner& corner : part.shape.corners) {
                if (counts(corner.at)) {
                    out = found ? std::max(out, how_far(corner.at)) : how_far(corner.at), found = true;
                }
            }
        }
        return out;
    }

private:
    const engine::ShapeModel& figure_;
    std::vector<engine::BonePose> stood_;
};

void put(Shape& to, Shape from, const engine::SkinCorner& on, const auto& where) {
    const auto first = static_cast<std::uint32_t>(to.corners.size());
    for (engine::ShapeCorner& corner : from.corners) {
        where(corner);
        to.corners.push_back(corner), to.skin.push_back(on);
    }
    for (const std::uint32_t corner : from.triangles) {
        to.triangles.push_back(first + corner);
    }
}
auto moved_by(Vec3 way) {
    return [way](engine::ShapeCorner& corner) {
        corner.at = corner.at + way;
    };
}

// A flat band from place to place, `wide` along x.
Shape band(const std::vector<Vec3>& path, float wide, float thick) {
    const auto n = static_cast<float>(path.size() - 1);
    return engine::bent(8, static_cast<int>(path.size()) - 1, [&](float round, float down) {
        const auto i = std::min(static_cast<std::size_t>(std::lround(down * n)), path.size() - 1);
        const Vec3 along = engine::unit(path[std::min(i + 1, path.size() - 1)] - path[i == 0 ? 0 : i - 1]), across = engine::unit(cross(along, {1, 0, 0}));
        return path[i] + Vec3{1, 0, 0} * (std::cos(round * kRound) * wide / 2) + across * (-std::sin(round * kRound) * thick);
    });
}

Shape on_head(const Measured& all, bool has_visor) {
    const Vec3 head = all.bone("head");
    const auto above = [&](float y) { return [&all, head, y](Vec3 v) { return v.y > head.y + y && std::abs(v.x - head.x) < 0.2F; }; };
    const float top = all.farthest([&](Vec3 v) { return std::abs(v.x - head.x) < 0.05F; }, [](Vec3 v) { return v.y; }, head.y + 0.2F);
    const float brow = top - (has_visor ? 0.105F : 0.125F), from = brow - head.y;
    const auto wide = [&](Vec3 v) { return std::abs(v.x - head.x); };
    const float half = all.farthest(above(from), wide, 0.08F) + 0.006F, back = all.farthest(above(from), [](Vec3 v) { return v.z; }, 0.08F) + 0.006F, front = all.farthest(above(from), [](Vec3 v) { return -v.z; }, 0.1F) + 0.008F;
    const float middle = (back - front) / 2, long_ = (back + front) / 2, high = top - brow + 0.012F;
    Shape out;
    const auto on = all.on("head");
    // Steeper at the sides than a ball, as cloth is that stands on a head.
    put(out, engine::bent(28, 9, [&](float round, float down) {
            const float a = round * kRound, up = std::cos(down * kRound / 4), r = std::pow(std::max(0.0F, 1 - std::pow(up, 2.6F)), 1 / 2.6F);
            return Vec3{head.x + std::cos(a) * r * half, brow + up * high, middle - std::sin(a) * r * long_};
        }), on, [](engine::ShapeCorner&) {});
    if (has_visor) {
        constexpr float kLong = 0.072F, kThick = 0.004F;
        put(out, engine::bent(24, 2, [&](float round, float down) {  // a closed sheet: its upper side, its edge, its lower side
                const float a = round * kRound, x = std::cos(a) * 0.80F, out_ = std::max(0.0F, std::sin(a));
                const float bend = 0.022F * x * x, edge = std::sqrt(std::max(0.0F, 1 - x * x));
                return Vec3{head.x + x * half, brow + 0.012F - bend - 0.012F * out_ + (down - 0.5F) * 2 * kThick, middle - edge * long_ * 0.97F - out_ * kLong};
            }), on, [](engine::ShapeCorner&) {});
        put(out, engine::bent(24, 1, [&](float round, float down) {  // and that filled, above and below
                const float a = round * kRound, x = std::cos(a) * 0.80F, out_ = std::max(0.0F, std::sin(a)) * (1 - down), edge = std::sqrt(std::max(0.0F, 1 - x * x));
                return Vec3{head.x + x * half, brow + 0.012F - 0.022F * x * x - 0.012F * out_ + kThick, middle - edge * long_ * 0.97F - out_ * kLong};
            }), on, [](engine::ShapeCorner&) {});
    } else {  // its rolled edge
        put(out, engine::bent(28, 6, [&](float round, float down) {
                const float a = round * kRound, b = down * kRound, r = 1.03F + 0.05F * std::cos(b);
                return Vec3{head.x + std::cos(a) * r * half, brow + 0.016F + 0.022F * std::sin(b), middle - std::sin(a) * r * long_};
            }), on, [](engine::ShapeCorner&) {});
    }
    return out;
}

Shape on_back(const Measured& all) {
    const Vec3 chest = all.bone("chest"), neck = all.bone("neck"), spine = all.bone("spine");
    const float high = neck.y - spine.y, middle = neck.y - 0.03F - high / 2;
    constexpr float kHalfWide = 0.135F, kHalfDeep = 0.062F;
    const auto depth = [&](float x, float y, float side) {  // how far its clothes reach there, to the back or to the front
        return all.farthest([&](Vec3 v) { return std::abs(v.x - x) < 0.035F && std::abs(v.y - y) < 0.035F; }, [&](Vec3 v) { return v.z * side; }, -1.0F);
    };
    float back = 0;
    for (float y = middle - high * 0.4F; y < middle + high * 0.4F; y += 0.04F) {
        back = std::max(back, depth(0, y, 1));
    }
    Shape out;
    const auto on = all.on("chest");
    put(out, engine::rounded_box({kHalfWide, high / 2, kHalfDeep}, 0.05F, 16), on, moved_by({chest.x, middle, back + kHalfDeep - 0.012F}));
    put(out, engine::rounded_box({kHalfWide * 0.80F, high * 0.19F, 0.026F}, 0.02F, 12), on, moved_by({chest.x, middle - high * 0.22F, back + kHalfDeep * 2 - 0.006F}));
    put(out, engine::rounded_box({kHalfWide * 0.72F, high * 0.10F, 0.014F}, 0.012F, 12), on, moved_by({chest.x, middle + high * 0.19F, back + kHalfDeep * 2 - 0.006F}));
    for (const float y : {0.33F, 0.05F}) {  // zips
        put(out, engine::rounded_box({kHalfWide * 0.95F, 0.005F, 0.004F}, 0.003F, 8), on, moved_by({chest.x, middle + high * y, back + kHalfDeep * 2 - 0.011F}));
    }
    put(out, engine::ring(0.028F, 0.005F, 14, 6), on, [&](engine::ShapeCorner& corner) {  // by which one lifts it
        corner.at = {corner.at.x + chest.x, middle + high / 2 + corner.at.z + 0.012F, back + kHalfDeep * 0.6F - corner.at.y}, corner.normal = {corner.normal.x, corner.normal.z, -corner.normal.y};
    });
    for (const float side : {-1.0F, 1.0F}) {  // straps, from its top over the shoulder and down to the ribs
        const float x = chest.x + side * 0.095F;
        const float top = all.farthest([&](Vec3 v) { return std::abs(v.x - x) < 0.02F && v.y < neck.y + 0.08F; }, [](Vec3 v) { return v.y; }, neck.y) + 0.010F;
        std::vector<Vec3> path{{x, middle + high * 0.42F, back + 0.02F}};
        const float near_top = top - 0.045F, behind = std::max(depth(x, near_top, 1), 0.02F) + 0.008F, before = std::max(depth(x, near_top, -1), 0.02F) + 0.008F;
        for (const float a : {0.0F, 0.25F, 0.5F, 0.75F, 1.0F}) {
            const float turn = a * kRound / 2;
            path.push_back({x, near_top + 0.045F * std::sin(turn), std::lerp(behind, -before, 0.5F - 0.5F * std::cos(turn))});
        }
        for (float y = near_top - 0.05F; y > middle - high * 0.15F; y -= 0.05F) {
            const float here = depth(x, y, -1);
            path.push_back({x + side * 0.02F * (near_top - y) / high, y, -(here > 0 ? here + 0.008F : -path.back().z)});
        }
        put(out, band(path, 0.045F, 0.006F), on, [](engine::ShapeCorner&) {});
    }
    return out;
}

// A hand as it was modelled: the fingers point away from the body and its palm looks down. When the arm hangs, `out` points to the ground.
struct Hand {
    Vec3 at, out, palm;
    engine::SkinCorner on;
};
Hand hand_of(const Measured& all, bool right) {
    const Vec3 at = all.bone(right ? "right hand" : "left hand"), elbow = all.bone(right ? "right forearm" : "left forearm"), out = engine::unit(at - elbow);
    const Vec3 down{0, -1, 0};
    return {at, out, engine::unit(down - out * dot(down, out)), all.on(right ? "right hand" : "left hand")};
}
// Turns what was made with y against the fingers, and z to where the palm looks, into the hand, `along` and `off` metres from its root.
auto into(const Hand& hand, float along, float off) {
    return [=](engine::ShapeCorner& corner) {
        const Vec3 y = hand.out * -1, z = hand.palm, x = cross(y, z), middle = hand.at + hand.out * along + hand.palm * off;
        const auto turned = [&](Vec3 v) { return x * v.x + y * v.y + z * v.z; };
        corner.at = middle + turned(corner.at), corner.normal = turned(corner.normal);
        const Vec3 way = turned({corner.along[0], corner.along[1], corner.along[2]});
        corner.along = {way.x, way.y, way.z, corner.along[3]};
    };
}

}  // namespace

Shape carried_by(const engine::ShapeModel& figure, Carried what) {
    const Measured all(figure);
    Shape out;
    switch (what) {
    case Carried::cap: return on_head(all, true);
    case Carried::beanie: return on_head(all, false);
    case Carried::backpack: return on_back(all);
    case Carried::tote: {  // hangs from the left hand by two handles
        const Hand hand = hand_of(all, false);
        constexpr float kHalfHigh = 0.17F, kGrip = 0.075F, kHandles = 0.14F;
        put(out, engine::rounded_box({0.16F, kHalfHigh, 0.045F}, 0.02F, 12), hand.on, into(hand, kGrip + kHandles + kHalfHigh, 0.02F));
        for (const float side : {-1.0F, 1.0F}) {
            std::vector<Vec3> path;
            for (int i = 0; i <= 10; ++i) {
                const float a = static_cast<float>(i) / 10 * kRound / 2;
                path.push_back({0, kHandles * std::sin(a), 0.07F * std::cos(a)});
            }
            put(out, band(path, 0.016F, 0.003F), hand.on, [&, side](engine::ShapeCorner& corner) {  // made along z, and turned to go along x
                std::swap(corner.at.x, corner.at.z), std::swap(corner.normal.x, corner.normal.z);
                corner.at.x = -corner.at.x, corner.normal.x = -corner.normal.x, corner.at.z += side * 0.03F;
                into(hand, kGrip + kHandles, 0.02F)(corner);
            });
        }
        return out;
    }
    case Carried::phone: {
        const Hand hand = hand_of(all, true);
        put(out, engine::rounded_box({0.036F, 0.075F, 0.0045F}, 0.004F, 8), hand.on, into(hand, 0.10F, 0.032F));
        return out;
    }
    case Carried::cup: {  // across the palm
        const Hand hand = hand_of(all, true);
        put(out, engine::bent(18, 5, [](float round, float down) {
                constexpr float kHigh = 0.115F;
                const float a = round * kRound, r = down < 0.1F ? down * 0.42F : 0.043F - 0.014F * down;
                return Vec3{std::cos(a) * r, kHigh * (0.5F - std::max(0.0F, down - 0.1F)), -std::sin(a) * r};
            }), hand.on, [&](engine::ShapeCorner& corner) {
            corner.at = {corner.at.y, corner.at.x, -corner.at.z}, corner.normal = {corner.normal.y, corner.normal.x, -corner.normal.z};
            into(hand, 0.085F, 0.055F)(corner);
        });
        return out;
    }
    case Carried::kinds: break;
    }
    return out;
}

}  // namespace street
