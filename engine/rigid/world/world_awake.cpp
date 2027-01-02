// Who is awake. What has been still for a while sleeps, and nearly all that a world does in a step it does only for those who are awake: thousands of
// bodies that stand about cost nothing. So the world keeps a list of the ones and a list of the others, and nobody has to look through all bodies.
#include <algorithm>
#include <cmath>
#include <vector>

#include "engine/base/trig.hpp"
#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {
// For bodies that are a metre thick, see Rules::finest.
constexpr float kStill = 0.05f;        // metres a second at the farthest corner
constexpr float kTrembles = 0.01f;     // metres: a jointed body that stays within that is still as well, however fast
constexpr float kStillFor = 0.5f;      // seconds
}  // namespace

// In order of their slots: the solver's result depends on the order in which it takes them.
void World::is_awake(std::uint32_t slot) { awake_.insert(std::ranges::lower_bound(awake_, slot), slot); }

void World::is_gone(std::uint32_t slot) {
    if (const auto at = std::ranges::lower_bound(awake_, slot); at != awake_.end() && *at == slot) {
        awake_.erase(at);
    }
    std::erase_if(sleeping_, [&](const Sleeping& one) { return one.slot == slot; });
}

void World::wake(BodyId id) {
    const std::uint32_t slot = bodies_[id.slot].lead;
    wake_group(slot);
    bodies_[slot].still = 0;
}

void World::wake_group(std::uint32_t slot) {
    if (!bodies_[slot].asleep) {
        return;
    }
    const std::uint32_t group = bodies_[slot].group;
    std::erase_if(sleeping_, [&](const Sleeping& one) {
        if (one.group != group) {
            return false;
        }
        bodies_[one.slot].asleep = false, bodies_[one.slot].still = 0;
        awake_.push_back(one.slot);
        return true;
    });
    std::ranges::sort(awake_);
}

// Forces wake a sleeper, or a push on it would be lost without a word. But many a caller adds the same force in every step, as gravity does, and what
// fell asleep under it would never sleep again. So it wakes if it is pushed otherwise than in the step in which it fell asleep, and by so much
// that it would not be taken for still: what changes less would let it fall asleep anyhow. Under a force that does not move it, it then sleeps once more.
// Only what comes through carry() is compared. The lift of a pool is missing now because the body sleeps, not because the water has gone.
void World::wake_stirred() {
    for (const std::uint32_t slot : stirred_) {
        const Body& b = bodies_[slot];
        if (!b.alive || !b.asleep || (b.asked.force == Vec3{} && b.asked.turning == Vec3{} && b.asked.along == 0)) {
            continue;
        }
        const auto faster = [&](const Load& l) { return (l.force - rules_.gravity * l.along) * (b.per_kilo / (1 + l.along * b.per_kilo)); };
        const auto whirls = [&](const Load& l) { return b.loose * l.turning * (1 / (1 + l.along * b.per_kilo)); };
        if (length(faster(b.asked) - faster(b.bore)) + length(whirls(b.asked) - whirls(b.bore)) * b.reach > kStill * std::sqrt(size_of(b)) / kStillFor) {
            wake_group(slot);
        }
    }
}

// What was still a little away when the step began is not woken by the search for contacts, but it may have been pushed since. It is awake from now on, or it would
// keep that speed in its sleep and start with it when something else wakes it, long after.
void World::wake_struck() {
    for (const Contact& c : contacts_) {
        for (const std::uint32_t slot : {c.a, c.b}) {
            if (const Body& b = bodies_[slot]; b.asleep && (b.velocity != Vec3{} || b.spin != Vec3{})) {
                wake_group(slot);
            }
        }
    }
}

// Who sleeps on does not keep the force for a later step. Not before it is known who is hit: whoever that wakes needs it in this one.
void World::forget_stirred() {
    for (const std::uint32_t slot : stirred_) {
        if (Body& b = bodies_[slot]; b.asleep) {
            b.force = b.turning = {}, b.along = 0, b.asked = {};
        }
    }
    stirred_.clear();
}

Box World::place_of(std::uint32_t slot, During time) const {
    const Body& b = bodies_[slot];
    const Bound now = just_round(slot);
    if (time == During::now) {
        return box_round({now.x0, now.y0, now.z0}, {now.x1, now.y1, now.z1});
    }
    // On its way it was also there where it came from, and turned otherwise.
    const Quat& by = bodies_[b.lead].turned;
    const float turned = 2 * std::sqrt(by.x * by.x + by.y * by.y + by.z * by.z) * b.reach;
    const Vec3 low{std::min(-b.moved.x, 0.0f) - turned, std::min(-b.moved.y, 0.0f) - turned, std::min(-b.moved.z, 0.0f) - turned};
    const Vec3 high{std::max(-b.moved.x, 0.0f) + turned, std::max(-b.moved.y, 0.0f) + turned, std::max(-b.moved.z, 0.0f) + turned};
    return box_round(Place{now.x0, now.y0, now.z0} + low, Place{now.x1, now.y1, now.z1} + high);
}

void World::note_places() {
    for (const std::uint32_t i : awake_) {
        each_solid(i, [&](std::uint32_t slot) {
            if (still_.has(slot)) {
                still_.take_out(slot);
                awake_places_.add(slot);
            }
        });
    }
    awake_places_.renew([&](std::uint32_t slot) { return active(slot); }, [&](std::uint32_t slot) { return place_of(slot, During::last_step); });
}

void World::fall_asleep(float seconds) {
    if (rules_.exact) {
        return;
    }
    restless_.assign(bodies_.size(), 0);
    for (const std::uint32_t i : moving_) {
        Body& b = bodies_[i];
        // Slow, or going nowhere: where a joint wants one thing and an edge another, a hand may tremble for ever.
        const bool slow = length(b.velocity) + length(b.spin) * b.reach < kStill * std::sqrt(size_of(b));
        const bool jointed = b.family != UINT32_MAX;
        const float turned = !jointed ? 0 : 2 * trig::acos(std::min(std::abs((back(b.rests.turn) * b.where.turn).w), 1.0f));
        if (slow || (jointed && length(b.where.at - b.rests.at) + turned * b.reach < kTrembles)) {
            b.still += seconds;
        } else {
            b.still = 0, b.rests = b.where;
        }
        if (b.still < kStillFor) {
            restless_[island(i)] = 1;
        }
    }
    const std::uint32_t first = next_group_;
    for (const std::uint32_t i : moving_) {
        if (const std::uint32_t root = island(i); restless_[root] == 0) {
            Body& b = bodies_[i];
            const Vec3 had = b.velocity;
            told_.push_back({Limit::fell_asleep, static_cast<double>(dot(had, had) / b.per_kilo + dot(b.spin, angular_momentum(body_of(i)))) / 2, body_of(i)});
            b.asleep = true;
            b.velocity = {}, b.spin = {};
            b.group = first + root;
            sleeping_.push_back({b.group, i});
            each_solid(i, [&](std::uint32_t slot) { still_.put(slot, place_of(slot, During::last_step)); });
            next_group_ = std::max(next_group_, first + root + 1);
        }
    }
    std::erase_if(awake_, [&](std::uint32_t i) { return bodies_[i].asleep; });
}

}  // namespace engine::rigid
