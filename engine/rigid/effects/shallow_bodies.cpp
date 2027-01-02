// What floats in the water of ShallowWater, and what it does to the water.
//
// A body sees the water round it as a plane, which may slope: so a wave lifts a raft, leans it, and pushes it down its slope. Only columns that no body
// covers are asked, or the water would answer to itself. The other way round each column notes how much water bodies take the place of, and its surface
// lies higher by that. The water then flows out from under a hull until it stands as high there as outside: by exactly what the hull displaces.
// Until then it pushes the hull harder, and that has to be reckoned too: it is what waves cost the body that makes them. For the same reason the plane that
// says how much the hull displaces follows the water only slowly: if it rose with every wave, the hull would grow in the water without anybody having
// pushed it down. Either way a raft that bobs would make waves out of nothing, and they would make it bob more, without end.
#include <algorithm>
#include <cmath>

#include "engine/rigid/effects/shallow.hpp"

namespace engine::rigid {

namespace {

constexpr int kRing = 2;             // columns round a body that it is asked about
constexpr int kFine = 3;             // so many lines each way through each column say how much of it a body covers
constexpr float kSteepest = 0.5f;    // that a body sees the surface slope
constexpr float kDragged = 0.5f;     // as in pool.cpp: of the water that a body takes the place of, so much goes along with it
constexpr float kCalms = 1.5f;       // a second, as there
constexpr float kAgainst = 1.05f;    // how badly the flat side of a box slips through the water
constexpr float kFollows = 3;        // seconds, of that plane
constexpr float kLags = 0.1f;        // its slope at most behind that of the water
constexpr float kWakesLevel = 0.01f, kWakesFlow = 0.1f;  // metres, metres a second: so much more or less than when it fell asleep

bool is_boxy(const Solid& solid) { return solid.shape == Shape::box || solid.shape == Shape::hull; }  // a hull as the box round it, for now

Vec3 wide_of(const Solid& solid, Quat turn) {  // from the middle to the farthest point along x, y and z
    if (solid.shape == Shape::ball) {
        return {solid.half.x, solid.half.x, solid.half.x};
    }
    const Mat3 m = matrix(turn);
    const auto reach = [&](Vec3 row) {
        return solid.shape == Shape::capsule ? std::abs(row.y) * solid.half.y + solid.half.x : std::abs(row.x) * solid.half.x + std::abs(row.y) * solid.half.y + std::abs(row.z) * solid.half.z;
    };
    return {reach(m.row[0]), reach(m.row[1]), reach(m.row[2])};
}

// How much of an upright line lies in the solid and below the plane dot(normal, p) = level, and whether the solid comes out of the water there. The line goes
// through x and z, all from the solid's middle.
struct Line {
    float under = 0;
    bool comes_out = false;
};
Line line_under(const Solid& solid, Quat home, float x, float z, Vec3 normal, float level) {
    const float surface = (level - normal.x * x - normal.z * z) / normal.y;
    float low = -1e6f, high = 1e6f;
    const Vec3 from = turned(home, {x, 0, z}), up = turned(home, {0, 1, 0});
    if (is_boxy(solid)) {
        const auto between = [&](float at, float way, float half) {
            if (std::abs(way) < 1e-6f) {
                if (std::abs(at) > half) {
                    high = low;
                }
                return;
            }
            const float a = (-half - at) / way, b = (half - at) / way;
            low = std::max(low, std::min(a, b)), high = std::min(high, std::max(a, b));
        };
        between(from.x, up.x, solid.half.x), between(from.y, up.y, solid.half.y), between(from.z, up.z, solid.half.z);
        return high > low ? Line{std::max(std::min(high, surface) - low, 0.0f), high > surface} : Line{};
    }
    // A capsule is a row of balls; seven of them are near enough for how its water is shared out. How much that is, is known exactly.
    const int balls = solid.shape == Shape::ball ? 1 : 7;
    float bottom = 1e6f, top = -1e6f;
    for (int i = 0; i < balls; ++i) {
        const float along = balls == 1 ? 0 : solid.half.y * (static_cast<float>(i) / 3 - 1);
        const Vec3 off = from - Vec3{0, along, 0};
        const float middle = -dot(off, up), deep = solid.half.x * solid.half.x - dot(off, off) + middle * middle;
        if (deep > 0) {
            const float half = std::sqrt(deep);
            bottom = std::min(bottom, middle - half), top = std::max(top, middle + half);
        }
    }
    return top > bottom ? Line{std::max(std::min(top, surface) - bottom, 0.0f), top > surface} : Line{};
}

}  // namespace

ShallowWater::Window ShallowWater::window(const Standing& body, Vec3 wide, int more) const {
    const Vec3 middle = body.where.at - setup_.corner;
    const auto column = [&](float metres, int most) { return static_cast<int>(std::floor(std::clamp(metres / setup_.cell, -4.0f, static_cast<float>(most) + 4))); };
    return {std::max(column(middle.x - wide.x, setup_.wide) - more, 0), std::max(column(middle.z - wide.z, setup_.deep) - more, 0),
            std::min(column(middle.x + wide.x, setup_.wide) + more, setup_.wide - 1), std::min(column(middle.z + wide.z, setup_.deep) + more, setup_.deep - 1)};
}

ShallowWater::Around ShallowWater::look_around(const Standing& body, Vec3 wide) const {
    const Vec3 middle = body.where.at - setup_.corner;
    const Window ring = window(body, wide, kRing);
    for (const bool also_covered : {false, true}) {  // where bodies lie side by side there may be no open water
        double count = 0, x1 = 0, z1 = 0, h1 = 0, xx = 0, xz = 0, zz = 0, xh = 0, zh = 0;
        Vec3 flows;
        for (int z = ring.north; z <= ring.south; ++z) {
            for (int x = ring.west; x <= ring.east; ++x) {
                const std::size_t i = at(x, z);
                if (depth_[i] == 0 || (lifted_[i] != 0 && !also_covered)) {
                    continue;
                }
                const double right = (x + 0.5) * static_cast<double>(setup_.cell) - static_cast<double>(middle.x), down = (z + 0.5) * static_cast<double>(setup_.cell) - static_cast<double>(middle.z), h = static_cast<double>(metres(level_of(i)));
                ++count, x1 += right, z1 += down, h1 += h, xx += right * right, xz += right * down, zz += down * down, xh += right * h, zh += down * h;
                flows = flows + flow(x, z);
            }
        }
        if (count == 0) {
            continue;
        }
        Around out;
        out.any = true;
        const double mx = x1 / count, mz = z1 / count, mh = h1 / count;
        const double a = xx / count - mx * mx, b = xz / count - mx * mz, c = zz / count - mz * mz, d = xh / count - mx * mh, e = zh / count - mz * mh, whole = a * c - b * b;
        const double cell2 = static_cast<double>(setup_.cell) * static_cast<double>(setup_.cell);
        double slope_x = 0, slope_z = 0;
        if (whole > 0.25 * cell2 * cell2) {  // not all in one line
            slope_x = std::clamp((d * c - e * b) / whole, -static_cast<double>(kSteepest), static_cast<double>(kSteepest));
            slope_z = std::clamp((e * a - d * b) / whole, -static_cast<double>(kSteepest), static_cast<double>(kSteepest));
        }
        out.level = static_cast<float>(mh - slope_x * mx - slope_z * mz);
        out.normal = unit({static_cast<float>(-slope_x), 1, static_cast<float>(-slope_z)});
        out.flow = flows * static_cast<float>(1 / count);
        return out;
    }
    return {};
}

// Where a body lies in the water, and which columns have to make room for it.
void ShallowWater::take_place(const Standing& body, float seconds) {
    const Solid& solid = body.solid;
    const Vec3 wide = wide_of(solid, body.where.turn), middle = body.where.at - setup_.corner;
    const Window all = window(body, wide, 0);
    if (all.west > all.east || all.north > all.south) {
        return;
    }
    const Around now = look_around(body, wide);
    if (!now.any) {
        return;
    }
    if (before_.size() <= body.body.slot) {
        before_.resize(body.body.slot + 1U);
    }
    Before& before = before_[body.body.slot];
    const bool known = before.round == body.body.round && before.act + 1 == acts_;
    Around slow = now;
    if (known) {
        const float share = std::min(seconds / kFollows, 1.0f);
        const auto follow = [&](float from, float to, float most) { return std::clamp(from + (to - from) * share, to - most, to + most); };  // never far behind a flood
        slow.level = follow(before.level, now.level, wide.y / 2);
        slow.normal = unit({follow(before.normal.x, now.normal.x, kLags), 1, follow(before.normal.z, now.normal.z, kLags)});
    }
    before.round = body.body.round, before.act = acts_, before.level = slow.level, before.normal = slow.normal;
    if (!known) {
        before.awake_level = kHighest * 9;  // whoever is new is asked at once
    }
    const float level = (slow.level - middle.y) * slow.normal.y;  // above the body's middle, straight to the plane
    if (level <= -body.reach) {
        return;
    }
    const Quat even = turn_from_to(slow.normal, {0, 1, 0});
    Under part = under(solid, even * body.where.turn, level);
    if (part.volume <= 0) {
        return;
    }
    part.middle = turned(back(even), part.middle);

    const std::size_t first = covered_.size();
    const Quat home = back(body.where.turn);
    float sum = 0;
    for (int z = all.north; z <= all.south; ++z) {
        for (int x = all.west; x <= all.east; ++x) {
            float here = 0, out = 0;
            for (int i = 0; i < kFine * kFine; ++i) {
                const float right = (static_cast<float>(x) + (static_cast<float>(i % kFine) + 0.5f) / kFine) * setup_.cell - middle.x, down = (static_cast<float>(z) + (static_cast<float>(i / kFine) + 0.5f) / kFine) * setup_.cell - middle.z;  // NOLINT(bugprone-integer-division): which row
                const Line line = line_under(solid, home, right, down, slow.normal, level);
                here += line.under, out += line.under > 0 && line.comes_out ? 1.0f : 0.0f;
            }
            if (here > 0) {
                covered_.push_back({x, z, here, here / (kFine * kFine), out / (kFine * kFine)}), sum += here;
            }
        }
    }
    if (covered_.size() == first) {  // it slipped between the lines
        const Window one = window(body, {}, 0);
        if (one.west > one.east || one.north > one.south) {
            return;
        }
        covered_.push_back({one.west, one.north, 1, 0, 0}), sum = 1;
    }
    const float units = part.volume / (setup_.cell * setup_.cell) * kUnits;
    for (std::size_t k = first; k < covered_.size(); ++k) {
        Covered& c = covered_[k];
        const std::size_t i = at(c.x, c.z);
        const auto lifts = static_cast<Units>(std::min(units * c.lifts / sum, 2 * wide.y * kUnits));
        lifts_[i] += lifts, c.lifts = metres(lifts);
        lifted_columns_.push_back(i);
    }
    lying_.push_back({body, now, slow, part, wide, first, covered_.size()});
}

// Lift and drag as in Pool::act_on(), where the reasons stand; but the surface may slope, the water may run, and under the hull it may stand higher or lower
// than round it: because it has not flown away yet, or is a wave.
void ShallowWater::act_on(World& world, const Lying& lies, float seconds) {
    const Standing& body = lies.body;
    const Solid& solid = body.solid;
    const Under& part = lies.part;
    const Vec3 wide = lies.wide, middle = body.where.at - setup_.corner, up = lies.slow.normal;
    const std::span<const Covered> covered = std::span(covered_).subspan(lies.first, lies.last - lies.first);
    Before& before = before_[body.body.slot];
    if (world.asleep(body.body)) {
        if (std::abs(before.awake_level - lies.now.level) < kWakesLevel && length(before.awake_flow - lies.now.flow) < kWakesFlow) {
            return;
        }
        world.wake(body.body);
    }
    before.awake_level = lies.now.level, before.awake_flow = lies.now.flow;

    // The top of the water under the hull slopes, and there it pushes the hull sideways by as much as the hull pushes the water. That is the whole of it: a wave
    // that carries a raft down its slope, and the wave before the bow that brakes it. Nothing is made or lost between the two.
    const float weighs = setup_.density * setup_.gravity;
    const auto slope = [&](int x, int z, std::size_t next) {  // by how much it falls from the column before to the one behind, halved
        const std::size_t i = at(x, z);
        const Units most = level_of(i);
        return metres(std::min(ground_[i - next] + depth_[i - next], most) - std::min(ground_[i + next] + depth_[i + next], most)) / 2;
    };
    Vec3 harder, turning;
    float under_it = 0, comes_out = 0;
    for (const Covered& c : covered) {
        const Vec3 arm{(static_cast<float>(c.x) + 0.5f) * setup_.cell - middle.x, 0, (static_cast<float>(c.z) + 0.5f) * setup_.cell - middle.z};
        const float surface = lies.slow.level - (up.x * arm.x + up.z * arm.z) / up.y;
        const float higher = std::max((metres(level_of(at(c.x, c.z))) - surface) * c.out, -c.deep);  // water only pushes and never pulls
        const float push = higher * weighs * setup_.cell * setup_.cell;
        harder.y += push, turning = turning + cross(arm, {0, push, 0});
        harder.x += c.lifts * slope(c.x, c.z, 1) * weighs * setup_.cell, harder.z += c.lifts * slope(c.x, c.z, line_) * weighs * setup_.cell;
        under_it += metres(depth_[at(c.x, c.z)]), comes_out += c.out;
    }
    const float displaced = setup_.density * part.volume, share = std::min(part.volume / rigid::volume(solid), 1.0f);
    // Deeper by a metre it is pushed up by so much more: once for what it displaces, and once more until that has flown away.
    const float stiff = 2 * setup_.density * setup_.gravity * comes_out * setup_.cell * setup_.cell, film = stiff * seconds * seconds;
    const float along = kDragged * displaced + film, mass = world.mass(body.body), whole = mass + along;
    const Vec3 velocity = world.velocity(body.body), past = velocity + cross(world.spin(body.body), part.middle) - lies.now.flow;
    // The water that goes along weighs on the body but is not its own. What slopes push it along with pushes that water as well, so a raft runs down a wave as
    // fast as the wave's own water; and of a drag only the body's own share is lost to it. So what the one gets the other has lost, but for rounding.
    const float own = mass / whole, both = std::min(1 / own, 2.0f);
    const Vec3 lift{harder.x * both, displaced * setup_.gravity - stiff * seconds * velocity.y, harder.z * both};
    const float speed = length(past), area = 4 * (wide.y * wide.z * std::abs(past.x) + wide.x * wide.z * std::abs(past.y) + wide.x * wide.y * std::abs(past.z)) / std::max(speed, 1e-6f);
    const float against = is_boxy(solid) ? kAgainst : kAgainst / 2;
    const float rate = std::min(area * against * setup_.density * share / 2 * speed / whole + kCalms * along / whole, 0.5f / seconds);
    const Vec3 drag = past * (-rate * whole);
    const float settles = std::min(stiff * seconds / whole + rate, 0.5f / seconds);
    world.carry_awake(body.body, lift + drag + Vec3{0, harder.y, 0}, cross(part.middle, lift + drag) + turning - world.angular_momentum(body.body) * settles, along);
    wet_.push_back({body.body, share, past});

    // What slows the body sets the water under it moving, and at most so much that it goes along with half of the difference.
    const float heavy = under_it * setup_.cell * setup_.cell * setup_.density;
    if (heavy > 0) {
        const auto faster = [&](float push, float most) { return std::clamp(-push * own * seconds / heavy, -std::abs(most) / 2, std::abs(most) / 2); };
        const Vec3 more{faster(drag.x, past.x), 0, faster(drag.z, past.z)};
        for (const Covered& c : covered) {
            push(c.x, c.z, more);
        }
    }
}

void ShallowWater::act(World& world, float seconds) {
    ++acts_;
    wet_.clear();
    near_.clear();
    lying_.clear();
    covered_.clear();
    lifted_columns_.clear();
    const Vec3 half{static_cast<float>(setup_.wide) * setup_.cell / 2, 0, static_cast<float>(setup_.deep) * setup_.cell / 2};
    world.around(setup_.corner + half, length(half) + kHighest, near_);
    for (const Standing& body : near_) {
        if (body.moves && body.ground == nullptr) {
            take_place(body, seconds);
        }
    }
    // First all take their place, and then all are pushed: a push that comes a step late would drive what bobs.
    std::ranges::fill(lifted_, 0);
    for (const std::size_t i : lifted_columns_) {
        lifted_[i] = lifts_[i];
    }
    for (const std::size_t i : lifted_columns_) {
        lifts_[i] = 0;
    }
    for (const Lying& lies : lying_) {
        act_on(world, lies, seconds);
    }
}

}  // namespace engine::rigid
