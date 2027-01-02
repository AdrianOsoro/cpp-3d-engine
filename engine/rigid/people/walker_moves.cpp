// How a walker gets along among what is near: walls to slide along, ground to stand on, steps to climb.
#include <algorithm>
#include <array>
#include <cmath>

#include "engine/rigid/people/walker.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {

constexpr float kTouches = Walker::kTouches;
constexpr float kProbe = 0.05f;     // metres: the ball that feels for the floor
constexpr float kRises = 0.005f;    // metres: less is no step
constexpr float kNothing = 1e-6f;
constexpr int kTurns = 6;           // so often it may meet something new in one step
constexpr float kApart = Walker::kApart;

Vec3 on_flat(Vec3 v) { return {v.x, 0, v.z}; }

}  // namespace

void Walker::look(const World& world, float reach) {
    const float apart = kApart * rules_.size();
    near_.clear();
    world.meet(solid_, where_, reach + apart, near_, {}, {.by = rules_.size()});
    walls_.clear();
    for (const Meeting& m : near_) {
        walls_.push_back({m.away, m.gap - apart, m.body});
        // Ground that is too steep is also an upright wall, or one would slide up it.
        if (const float flat = length(on_flat(m.away)); m.away.y > 0.01f && too_steep(m.away)) {
            walls_.push_back({on_flat(m.away) * (1 / flat), std::max(0.0f, m.gap - apart) / flat, m.body});
        }
    }
}

// How far it gets of `way`: up to the first wall, then along that, and between two along the line in which they meet.
Vec3 Walker::slide(Vec3 way, How how) {
    Vec3 gone, left = way;
    std::array<Vec3, kTurns> met;
    BodyId last;
    std::size_t many = 0;
    float time = 1;
    while (many < met.size()) {
        const Wall* first = nullptr;
        float when = time;
        for (const Wall& w : walls_) {
            const float towards = -dot(left, w.out);
            if (towards < kNothing) {
                continue;
            }
            if (const float t = std::max(0.0f, w.gap + dot(gone, w.out)) / towards; t < when) {
                first = &w, when = t;
            }
        }
        gone = gone + left * when;
        time -= when;
        if (first == nullptr || time <= 0 || how == How::straight) {
            return gone;
        }
        const Vec3 out = first->out;
        last = first->body;
        if (how == How::walks && !too_steep(out)) {  // up onto the next slope, as fast on the flat as before
            left.y = -(left.x * out.x + left.z * out.z) / out.y;
        } else {
            left = left - out * dot(left, out);
        }
        for (std::size_t i = 0; i < many; ++i) {
            if (dot(left, met[i]) < -kNothing) {
                const Vec3 line = cross(out, met[i]);
                left = dot(line, line) > kNothing ? unit(line) * dot(way, unit(line)) : Vec3{};
            }
        }
        met[many++] = out;
        if (dot(left, way) <= 0 || std::any_of(met.begin(), met.begin() + static_cast<std::ptrdiff_t>(many), [&](Vec3 m) { return dot(left, m) < -1e-4f; })) {
            return gone;  // a corner
        }
    }
    if (const float by = length(left) * time; by > short_.by) {
        short_ = {by, last};
    }
    return gone;
}

void Walker::move(const World& world, Vec3 way, How how) {
    const float most = rules_.radius / 2;  // at once: what is near is known for so far only, and nothing thin may be jumped over
    const int parts = std::max(1, static_cast<int>(std::ceil(length(way) / most)));
    const Vec3 each = way * (1 / static_cast<float>(parts));
    for (int i = 0; i < parts; ++i) {
        look(world, length(each));
        // First out of what it is in.
        for (int turn = 0; turn < 4; ++turn) {
            const auto deepest = std::ranges::min_element(walls_, {}, &Wall::gap);
            if (deepest == walls_.end() || deepest->gap > -kNothing) {
                break;
            }
            const Vec3 out = deepest->out * -deepest->gap;
            where_.at = where_.at + out;
            for (Wall& w : walls_) {
                w.gap += dot(out, w.out);
            }
        }
        const Vec3 gone = slide(each, how);
        where_.at = where_.at + gone;
        if (dot(gone, gone) < kNothing * kNothing) {
            return;
        }
    }
}

bool Walker::find_ground(const World& world, float deep) {
    look(world, kTouches * rules_.size());
    const Meeting* best = nullptr;
    for (const Meeting& m : near_) {
        best = m.away.y > (best == nullptr ? 0.01f : best->away.y) ? &m : best;
    }
    if (best == nullptr) {
        return false;
    }
    const Vec3 away = best->away;
    carried_ = best->velocity;
    stands_on_ = world.whole(best->body);
    bends_ = cross(world.spin(best->body), best->velocity - world.velocity(best->body));
    side_ = too_steep(away) ? Vec3{0, 1, 0} : away;
    if (!too_steep(away)) {
        return true;
    }
    // Between two steep sides one stands as well, if there is no way down; and on the edge of a step, which its round foot meets at a slant.
    const Short was = short_;
    const float down = slide({0, -0.1f * rules_.size(), 0}, How::slides).y;
    short_ = was;  // that was only a question
    return down > -0.02f * rules_.size() || floor_below(world, deep);
}

// Is what lies straight below its middle, no deeper than `deep`, something to stand on? Asked with a small ball.
bool Walker::floor_below(const World& world, float deep) {
    const float probe = kProbe * rules_.size();
    near_.clear();
    world.meet({.shape = Shape::ball, .half = {probe, 0, 0}}, {feet() + Vec3{0, probe, 0}, {}}, deep, near_, {}, {.by = rules_.size()});
    float least = deep;
    bool stands = false;
    for (const Meeting& m : near_) {
        if (m.away.y > 0.01f && m.gap / m.away.y < least) {
            least = m.gap / m.away.y, stands = !too_steep(m.away);
        }
    }
    return stands;
}

// Up, ahead and down again. Kept only if that ends on ground, and farther ahead than before.
bool Walker::climb(const World& world, Vec3 way) {
    const Transform before = where_;
    const Short was = short_;
    move(world, {0, rules_.step, 0}, How::straight);
    const Place high = where_.at;
    move(world, way, How::slides);
    const Vec3 ahead = on_flat(where_.at - high);
    if (dot(ahead, way) > 0.1f * dot(way, way)) {
        move(world, {0, before.at.y > where_.at.y ? 0.0f : -static_cast<float>(where_.at.y - before.at.y), 0}, How::straight);
        // Higher than before, but no more than a step: its round foot may have slid up an edge beyond that. And the floor that it came from is no floor to climb onto.
        const auto stands_higher = [&] {
            const float higher = static_cast<float>(where_.at.y - before.at.y);
            const float rises = kRises * rules_.size();
            return higher > rises && higher <= rules_.step + kApart * rules_.size() && find_ground(world, higher - rises);
        };
        const Transform there = where_;
        if (stands_higher()) {
            return true;
        }
        // On the edge of a step its round foot meets the ground at a slant. Is there level ground a little farther on?
        move(world, {0, static_cast<float>(high.y - where_.at.y), 0}, How::straight);
        move(world, unit(way) * rules_.radius, How::slides);
        move(world, {0, static_cast<float>(before.at.y - where_.at.y), 0}, How::straight);
        if (there.at.y > before.at.y && stands_higher()) {
            where_ = there;
            return true;
        }
    }
    where_ = before, short_ = was;
    return false;
}

}  // namespace engine::rigid
