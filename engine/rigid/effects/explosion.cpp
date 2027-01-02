#include "engine/rigid/effects/explosion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "engine/base/trig.hpp"
#include "engine/rigid/shapes/ray.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

struct Patch {
    Vec3 at, out;  // from the body's middle, and away from it with length 1
    float area = 0;
};

constexpr float kPatch = 0.25f;  // metres that a patch of a box is wide, or less
constexpr int kMost = 8;         // but no more than so many side by side

void cut_box(Vec3 half, std::vector<Patch>& out) {
    const std::array<Vec3, 3> axis{Vec3{half.x, 0, 0}, Vec3{0, half.y, 0}, Vec3{0, 0, half.z}};
    const auto parts = [](Vec3 edge) { return std::clamp(static_cast<int>(std::ceil(2 * length(edge) / kPatch)), 1, kMost); };
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 u = axis[(i + 1) % 3], v = axis[(i + 2) % 3];
        const int across = parts(u), up = parts(v);
        const float area = 4 * length(u) * length(v) / static_cast<float>(across * up), far = length(axis[i]);
        for (int k = 0; k < across * up && far > 0; ++k) {
            const int column = k % across, row = k / across;
            const Vec3 on_face = u * (static_cast<float>(2 * column + 1) / static_cast<float>(across) - 1) + v * (static_cast<float>(2 * row + 1) / static_cast<float>(up) - 1);
            out.push_back({axis[i] + on_face, axis[i] * (1 / far), area});
            out.push_back({on_face - axis[i], axis[i] * (-1 / far), area});
        }
    }
}

// A ball, or with `line` a capsule: the ball's halves are moved apart, and a cylinder comes between.
void cut_round(float radius, float line, std::vector<Patch>& out) {
    constexpr int kPoints = 64, kRound = 16;
    constexpr float kGolden = 2.399963f, kWhole = 2 * std::numbers::pi_v<float>;  // each a golden angle on from the last: evenly over the ball
    for (int i = 0; i < kPoints; ++i) {
        const float y = 1 - (2 * static_cast<float>(i) + 1) / kPoints, wide = std::sqrt(1 - y * y), round = kGolden * static_cast<float>(i);
        const Vec3 away{wide * trig::cos(round), y, wide * trig::sin(round)};
        out.push_back({away * radius + Vec3{0, y > 0 ? line : -line, 0}, away, 2 * kWhole * radius * radius / kPoints});
    }
    const int rings = line > 0 ? std::clamp(static_cast<int>(std::ceil(2 * line / kPatch)), 1, kMost) : 0;
    for (int k = 0; k < rings * kRound; ++k) {
        const float round = kWhole * static_cast<float>(k % kRound) / kRound;
        const Vec3 away{trig::cos(round), 0, trig::sin(round)};
        const int ring = k / kRound;
        out.push_back({away * radius + Vec3{0, line * (static_cast<float>(2 * ring + 1) / static_cast<float>(rings) - 1), 0}, away, kWhole * radius * 2 * line / static_cast<float>(rings * kRound)});
    }
}

// Could something of `other` be between the blast and `one`? Both as balls: how near does it come to the line between them?
bool may_shelter(const Standing& other, const Standing& one, Place from) {
    if (other.ground != nullptr) {
        return true;
    }
    const Vec3 way = one.where.at - from, to = other.where.at - from;
    const float share = std::clamp(dot(to, way) / std::max(dot(way, way), 1e-12f), 0.0f, 1.0f);
    const Vec3 off = to - way * share;
    const float both = other.reach + one.reach;
    return dot(off, off) <= both * both;
}

bool is_free(Place from, Vec3 way, const std::vector<const Standing*>& between) {
    constexpr float kThere = 0.999f;  // what is met this late is the patch itself, or lies against it
    return std::ranges::none_of(between, [&](const Standing* s) {
        const Vec3 start = from - s->where.at;
        if (s->ground != nullptr) {
            const Quat in = back(s->where.turn);
            return s->ground->stops(turned(in, start), turned(in, way), 0) < kThere;
        }
        return enters(s->solid, s->where.turn, start, way) < kThere;
    });
}

struct Sum {
    Vec3 push, turning;
    float seen = 0;
};

Sum press(const Explosion& e, const Standing& body, const std::vector<Standing>& all) {
    std::vector<const Standing*> between;
    for (const Standing& other : all) {
        if (&other != &body && may_shelter(other, body, e.at)) {
            between.push_back(&other);
        }
    }
    std::vector<Patch> patches;
    if (body.solid.shape == Shape::box || body.solid.shape == Shape::hull) {  // a hull as the box round it, for now
        cut_box(body.solid.half, patches);
    } else {
        cut_round(body.solid.half.x, body.solid.shape == Shape::capsule ? body.solid.half.y : 0, patches);
    }
    Sum sum;
    float whole = 0;
    const Vec3 middle = body.where.at - e.at;
    for (const Patch& patch : patches) {
        const Vec3 arm = turned(body.where.turn, patch.at), out = turned(body.where.turn, patch.out), way = middle + arm;
        const float far = length(way), facing = -dot(way, out);
        if (facing <= 0 || far >= e.reach) {
            continue;
        }
        const float hard = blast(e, far) * patch.area * facing / far;  // aslant it meets less of it
        whole += hard;
        if (is_free(e.at, way, between)) {
            sum.push = sum.push - out * hard;
            sum.turning = sum.turning - cross(arm, out) * hard;
            sum.seen += hard;
        }
    }
    sum.seen = whole > 0 ? sum.seen / whole : 0;
    return sum;
}

}  // namespace

float blast(const Explosion& e, float metres) {
    if (metres >= e.reach) {
        return 0;
    }
    const float part = metres / e.reach, left = 1 - part * part;
    return e.strength / std::max(metres, e.core) * left * left;
}

std::vector<Blown> explode(World& world, const Explosion& e, Jobs* jobs) {
    std::vector<Standing> all;
    world.around(e.at, e.reach, all);
    std::vector<Sum> sums(all.size());
    share_out(jobs, all.size(), 4, [&](std::size_t i) {
        if (all[i].moves) {
            sums[i] = press(e, all[i], all);
        }
    });
    std::vector<Blown> out;
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (sums[i].seen > 0) {
            world.push_and_turn(all[i].body, sums[i].push, sums[i].turning);
            out.push_back({all[i].body, sums[i].push, sums[i].seen});
        }
    }
    return out;
}

}  // namespace engine::rigid
