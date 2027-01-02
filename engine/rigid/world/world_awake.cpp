// Who is awake. What has been still for a while sleeps, and nearly all that a world does in a step it does only for those who are awake: thousands of
// bodies that stand about cost nothing. So the world keeps a list of the ones and a list of the others, and nobody has to look through all bodies.
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "engine/rigid/world/world_parts.hpp"

namespace engine::rigid {

namespace {
// For bodies that are a metre thick, see Rules::finest.
constexpr float kStill = 0.05f;        // metres a second at the farthest corner
constexpr float kTrembles = 0.01f;     // metres: a jointed body that stays within that is still as well, however fast
constexpr float kStillFor = 0.5f;      // seconds
constexpr float kNowhere = 0.00125f;   // metres: who stays within that all the time only trembles, as thin planks on each other do for ever. Who starts with 1 cm/s2 gets farther.
constexpr float kOfReach = 0.005f;     // but for a die that would be far: no more than that of the way from its middle to its farthest corner
constexpr float kCreptBy = 0.01f;      // metres in that time: who goes farther is on its way. Less will not do, in a pile that settles each layer sinks into the next by 0.9 mm a second
constexpr float kCarried = 0.5f;       // of its weight
constexpr float kBalanced = 0.025f;    // metres a second squared that are left of lift and weight: a boat is within a millimetre of where it floats at rest
constexpr float kHangs = 0.1f;         // so much slower has to be what only hangs
constexpr float kGains = 0.003f;       // metres a second: by so much it may be faster in the second half of that time than in the first. In a pile that settles it is up to 2, and a block on a slope of 1 : 800 without friction gains 3
constexpr float kGainsHanging = 0.0001f;  // what hangs does not tremble, and a small swing gains little
constexpr float kFull = 0.99f;         // of its strength: a motor or a brake that gives so much has no more
constexpr float kCreeps = 0.0005f;     // metres or radians a second: a spring or a motor that is slower has done its work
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
    Body& b = bodies_[slot];
    b.still = 0, b.rests = b.where, b.since = 0, b.half = 0;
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
        Body& b = bodies_[one.slot];
        b.asleep = false, b.still = 0, b.rests = b.where, b.since = 0, b.half = 0;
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

// Who is slow is not at rest yet: a ball at the top of its flight is slow as well, and a stone in empty space. Something has to hold an island.
void World::find_holds(float seconds) {
    held_.assign(bodies_.size(), Held::by_nothing);
    restless_.assign(bodies_.size(), 0);
    lifted_.assign(bodies_.size(), {});
    for (const std::uint32_t i : moving_) {
        const Body& b = bodies_[i];
        Lifted& all = lifted_[island(i)];
        all.by = all.by + b.rises * (1 / b.per_kilo), all.goes = all.goes + b.velocity * (1 / b.per_kilo), all.mass += 1 / b.per_kilo;
    }
    const auto stands = [&](std::uint32_t slot) { return bodies_[slot].per_kilo == 0; };
    for (const Contact& c : contacts_) {
        if (stands(c.a) == stands(c.b) || !active(stands(c.a) ? c.b : c.a)) {
            continue;
        }
        Lifted& all = lifted_[island(stands(c.a) ? c.b : c.a)];
        for (const Contact::Point& p : std::span(c.point).first(static_cast<std::size_t>(c.count))) {
            all.stands = all.stands + p.given * ((stands(c.a) ? 1 : -1) / seconds), all.touches = all.touches || p.push > 0;
        }
    }
    for (const std::uint32_t i : joint_order_) {
        const Joint& j = joints_[i];
        if (!j.alive) {
            continue;  // it has just broken
        }
        const std::uint32_t moves = stands(j.a) ? j.b : j.a;
        const bool turns = j.kind == JointKind::ball, brakes = j.motor.strength > 0 && j.motor.speed == 0, drives = j.motor.strength > 0 && j.motor.speed != 0;
        const bool does_all = brakes || drives ? (turns ? length(j.twist) : std::abs(j.drive)) > kFull * j.motor.strength * j.part : false;
        if (stands(j.a) || stands(j.b)) {
            Held& is = held_[island(moves)];
            is = std::max(is, brakes && !does_all ? Held::by_contacts : Held::by_joints);  // a brake that could do more holds as well as friction on a floor
        }
        const bool hardly = j.kind != JointKind::ball && j.kind != JointKind::weld && std::abs(speed_along(bodies_[j.a], bodies_[j.b], j.ready.free)) < kCreeps;
        const bool at_end = j.motor.speed > 0 ? j.measure >= j.high : j.measure <= j.low;
        if ((drives && !at_end && !(does_all && hardly)) || (j.spring.hertz > 0 && !hardly)) {  // a motor that does all it can and gets nowhere is stopped
            restless_[island(moves)] = 1;
        }
    }
    // A floor holds if it bears half of the weight, or water, a wind or a net if they do or both together: what bobs or is pressed on is never quite balanced. Who
    // only leans on a wall is not held by it. In water nothing rubs, and whoever sleeps at the end of a bob lies too high for ever. So they fall asleep in a step
    // in which lift and weight come to nothing and they hardly rise or sink: a bob passes the right height as well, but fast.
    const Vec3 g = rules_.gravity;
    for (const std::uint32_t one : moving_) {
        const std::uint32_t i = island(one);  // itself it may be asleep, if it is only near
        Lifted& all = lifted_[i];
        if (std::exchange(all.judged, true)) {
            continue;
        }
        const Vec3 stands_by = all.stands * (1 / all.mass), rises = all.by * (1 / all.mass) + stands_by;
        const float enough = -kCarried * dot(g, g);
        if (all.touches && dot(stands_by, g) <= enough) {
            held_[i] = Held::by_contacts;
        } else if (held_[i] == Held::by_nothing && g != Vec3{} && dot(rises, g) < enough) {
            held_[i] = Held::by_forces;
            const Vec3 up = g * (-1 / length(g));  // a breeze may push it aside meanwhile
            const float left = std::abs(dot(rises + g, up)), climbs = std::abs(dot(all.goes, up)) / all.mass;
            restless_[i] = restless_[i] != 0 || left > kBalanced || climbs > kHangs * kStill ? 1 : 0;
        }
    }
}

bool World::lies_still(const Body& b, Held held) const {
    const float fast = length(b.velocity) + length(b.spin) * b.reach, faster = std::sqrt(size_of(b)), slow = kStill * faster;
    const bool jointed = b.family != UINT32_MAX;
    const Quat by = back(b.rests.turn) * b.where.turn;
    const float turned = b.solid.shape == Shape::ball && !jointed ? 0 : 2 * length(Vec3{by.x, by.y, by.z});  // a ball that spins where it lies goes nowhere
    const float gone = length(b.where.at - b.rests.at) + turned * b.reach;
    // Slow as it is, it may be about to go: down a gentle slope, or back from the end of a swing. The way in each half is compared, and not the speed at two moments:
    // in a pile everyone trembles by some millimetres a second and gets nowhere.
    float gains = 0;
    if (b.since >= kStillFor && b.half > 0 && b.since > b.half) {
        const float early = 1 / b.half, late = 1 / (b.since - b.half);
        const Quat one = b.halfway.turn * back(b.rests.turn), two = b.where.turn * back(b.halfway.turn);
        const auto spun = [](const Quat& q) { return Vec3{q.x, q.y, q.z} * (q.w < 0 ? -2.0f : 2.0f); };
        gains = length((b.where.at - b.halfway.at) * late - (b.halfway.at - b.rests.at) * early);
        gains += b.solid.shape == Shape::ball && !jointed ? 0 : length(spun(two) * late - spun(one) * early) * b.reach;
    }
    switch (held) {
        case Held::by_nothing: return fast == 0;
        case Held::by_joints: return fast < slow * kHangs && gains < kGainsHanging * faster && gone < kCreptBy * size_of(b);  // or a pendulum with a small swing would stop
        case Held::by_forces: return fast < slow || (jointed && gone < kTrembles);  // what a breeze drives over a lake so slowly may stop
        case Held::by_contacts: break;
    }
    // Slow, or going nowhere: where a joint wants one thing and an edge another, a hand may tremble for ever.
    return (fast < slow && gains < kGains * faster && gone < std::max(kCreptBy * size_of(b), kRoundedOff * b.reach)) || gone < (jointed ? kTrembles : std::min(kNowhere, kOfReach * b.reach));
}

void World::fall_asleep(float seconds) {
    if (rules_.exact || !rules_.sleep) {
        return;
    }
    find_holds(seconds);
    for (const std::uint32_t i : moving_) {
        Body& b = bodies_[i];
        const std::uint32_t root = island(i);
        b.since += seconds;
        if (b.half == 0 && b.since >= kStillFor / 2) {
            b.halfway = b.where, b.half = b.since;
        }
        if (const bool still = b.sleeps && lies_still(b, held_[root]); !still || b.since >= kStillFor) {
            b.still = still ? b.still + seconds : 0, b.rests = b.where, b.since = 0, b.half = 0;  // anew, or whoever waits for others creeps too far in the end
        } else {
            b.still += seconds;
        }
        if (b.still < kStillFor) {
            restless_[root] = 1;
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
