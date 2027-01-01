// Scenes that nobody would think of: bodies of every shape, from a grain to a house, from cork to gold, resting and at 30 m/s, joined, struck, woken and
// taken away in the middle. Nothing is known of how each should end, but some things hold of all: every number is finite, there is no more energy than
// somebody put in, what lies still does not lie in something else, nobody gets through the floor, and any number of threads ends with the same.
//   engine_rigid_scenes_test 5000 20000         plays those scenes and tells which are wrong, without stopping
//   engine_rigid_scenes_test 5000 20000 fast    the same with up to 300 m/s and 300 radians a second
// Known: of the first 1000 scenes 8 are wrong, most with grams that whirl on a joint, and of the fast ones one in twenty. What whirls by more than half a
// round within a step answers a push otherwise at its end than at its beginning, and the solver knows only the beginning.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/rigid/world/world.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;
using namespace engine::rigid;

namespace {

constexpr float kStep = 1.0f / 60, kWide = 200;  // metres: half the floor's edge
constexpr int kSteps = 600;

struct Result {
    std::uint64_t state = 0;  // all places, turns and speeds of all steps, mixed
    std::string wrong;        // what was, if anything
};

class Scene {
public:
    Scene(std::uint32_t seed, bool very_fast) : dice_{seed * 2654435761U + 1}, world_({.gravity = {0, chance(8) ? 0 : -9.81f, 0}, .parts = chance(6) ? 2 : 4}) {
        fastest_ = very_fast ? 300 : 30, spins_ = very_fast ? 300 : 20;
        fast_ = chance(3), wide_sizes_ = chance(2), joined_ = chance(2), heavy_and_light_ = chance(2);
        Setup floor;
        floor.solid.half = {kWide, 5, kWide}, floor.where.at = {0, -5, 0}, floor.density = 0, floor.friction = between(0, 1);
        world_.add(floor);
        for (int i = 0, n = pick(6); i < n; ++i) {
            Setup s = something();
            s.density = 0, s.velocity = s.spin = {};
            put(s);
        }
        for (int i = 0, n = 3 + pick(40); i < n; ++i) {
            add();
        }
        for (int i = 0, n = joined_ ? pick(8) : 0; i < n; ++i) {
            add_rig();
        }
        had_.fill(energy());
    }

    Result play(Jobs* jobs) {
        Result r;
        for (int i = 0; i < kSteps && r.wrong.empty(); ++i) {
            if (chance(40) && i < kSteps / 2) {
                disturb();
            }
            world_.step(kStep, jobs);
            look(r, i);
        }
        if (r.wrong.empty()) {
            look_how_deep(r);
        }
        return r;
    }

private:
    std::uint32_t pick(std::uint32_t below) { return dice_.next(below); }
    bool chance(std::uint32_t of) { return pick(of) == 0; }
    float between(float low, float high) { return low + (high - low) * static_cast<float>(pick(10'001)) / 10'000; }
    float any_size(float low, float high) { return low * std::pow(high / low, between(0, 1)); }
    Vec3 any_way(float most) { return Vec3{between(-1, 1), between(-1, 1), between(-1, 1)} * most; }

    Setup something() {
        Setup s;
        s.solid.shape = static_cast<Shape>(pick(3));
        const float size = wide_sizes_ ? any_size(0.02f, 3) : any_size(0.15f, 0.6f);
        s.solid.half = {size * between(0.3f, 1), size * between(0.3f, 1), size * between(0.3f, 1)};
        s.where = {{between(-4, 4), between(0.2f, 12), between(-4, 4)}, evened({between(-1, 1), between(-1, 1), between(-1, 1), 1.1f})};
        s.density = heavy_and_light_ ? any_size(2, 20'000) : 500;
        s.friction = between(0, 1), s.bounce = chance(3) ? between(0, 1) : 0, s.rolling = between(0, 0.1f);
        if (chance(2)) {
            s.velocity = any_way(fast_ ? any_size(1, fastest_) : 5), s.spin = any_way(fast_ ? any_size(1, spins_) : 5);
        }
        return s;
    }
    // Only where there is room: bodies that begin in each other are pushed apart, and that is energy from nowhere.
    bool room_for(const Setup& s) {
        std::vector<Meeting> near;
        world_.meet(s.solid, s.where, 0.01f, near);
        return near.empty();
    }
    BodyId put(const Setup& s) {
        if (!room_for(s)) {
            return {};
        }
        const BodyId id = world_.add(s);
        if (world_.mass(id) > 0) {
            all_.push_back(id);
        }
        return id;
    }
    void add() {
        if (!chance(5)) {
            put(something());
            return;
        }
        std::vector<Setup> parts{something()};
        for (int i = 0, n = 1 + pick(4); i < n; ++i) {  // beside each other or through each other, as it comes
            Setup next = something();
            next.where.at = parts.back().where.at + turned(parts.back().where.turn, any_way(length(parts.back().solid.half)));
            parts.push_back(next);
        }
        if (std::ranges::all_of(parts, [&](const Setup& s) { return room_for(s); })) {
            all_.push_back(world_.add_whole(parts, parts.front().velocity, parts.front().spin));
        }
    }
    // Some that hang on each other: a chain or a bush, each joint at or near the surfaces of its two, and none much larger or heavier than the
    // others. Long levers without weight and a gram between two tons are more than joints promise to hold.
    void add_rig() {
        std::vector<BodyId> rig;
        std::vector<float> wide;
        const Setup like = something();
        for (int i = 0, n = 2 + pick(6); i < n; ++i) {
            Setup s = something();
            const float size = length(like.solid.half) * between(0.6f, 1.4f);
            s.solid.half = Vec3{between(0.5f, 1), between(0.5f, 1), between(0.5f, 1)} * size, s.density = like.density * between(0.5f, 2);
            s.velocity = like.velocity;  // a joint that is torn from the first moment tells nothing
            const std::uint32_t on = rig.empty() ? 0 : pick(static_cast<std::uint32_t>(rig.size()));
            const float reach = s.solid.shape == Shape::box ? length(s.solid.half) : s.solid.half.x + (s.solid.shape == Shape::capsule ? s.solid.half.y : 0);
            Place at = s.where.at;
            if (!rig.empty()) {
                const Vec3 way = unit(any_way(1) + Vec3{0, -1.1f, 0});
                at = world_.where(rig[on]).at + way * wide[on];
                s.where.at = at + way * reach;
            }
            const BodyId id = put(s);
            if (id == BodyId{}) {
                continue;
            }
            if (!rig.empty()) {
                join(rig[on], id, at);
            }
            rig.push_back(id), wide.push_back(reach);
        }
    }
    void join(BodyId a, BodyId b, Place at) {
        JointSetup s{.kind = static_cast<JointKind>(pick(5)), .a = a, .b = b, .at = at};
        s.end = world_.where(b).at, s.axis = any_way(1) + Vec3{0, 1.2f, 0};
        if (s.kind == JointKind::rope) {
            s.high = length(s.end - s.at);
        } else if (chance(2)) {
            s.low = -between(0, 1), s.high = between(0, 1);
        }
        if (s.kind == JointKind::ball && chance(2)) {
            s.lean = between(0.05f, 2);
        }
        if (chance(3)) {
            s.motor = {.speed = 0, .strength = any_size(0.1f, 1000)};  // a brake
        }
        if (chance(4)) {
            s.breaks = any_size(10, 1e5f);
        }
        if (chance(4)) {
            s.breaks_turning = any_size(10, 1e5f);
        }
        s.touch = chance(3);
        joints_.push_back(world_.connect(s));
    }
    void disturb() {
        const double before = energy();
        if (const std::uint32_t what = pick(5); what == 0 || all_.empty()) {
            add();
        } else {
            const std::uint32_t i = pick(static_cast<std::uint32_t>(all_.size()));
            if (what == 1) {
                CHECK(world_.remove(all_[i]));
                all_.erase(all_.begin() + i);
            } else if (what == 2 && !joints_.empty()) {
                world_.disconnect(joints_[pick(static_cast<std::uint32_t>(joints_.size()))]);
            } else if (what == 3) {
                const Vec3 push = any_way(5 * world_.mass(all_[i])), at = any_way(0.1f);
                world_.push(all_[i], push, at);
            } else {
                world_.wake(all_[i]);
            }
        }
        const double more = std::max(0.0, energy() - before);
        std::ranges::for_each(had_, [&](double& had) { had += more; });
    }

    double energy() const {
        double all = 0;
        for (const BodyId id : all_) {
            const double mass = world_.mass(id);
            const Vec3 v = world_.velocity(id);
            all += mass * static_cast<double>(dot(v, v)) / 2 + static_cast<double>(dot(world_.angular_momentum(id), world_.spin(id))) / 2;
            all -= mass * static_cast<double>(world_.rules().gravity.y) * (world_.where(id).at.y + 1);
        }
        return all;
    }

    void look(Result& r, int step) {
        const auto mix = [&](auto number) { r.state = (r.state ^ std::bit_cast<std::conditional_t<sizeof(number) == 8, std::uint64_t, std::uint32_t>>(number)) * 0x100000001b3ULL; };
        for (const BodyId id : all_) {
            const Transform& w = world_.where(id);
            const Vec3 v = world_.velocity(id), s = world_.spin(id);
            mix(w.at.x), mix(w.at.y), mix(w.at.z), mix(w.turn.x), mix(w.turn.y), mix(w.turn.z), mix(w.turn.w), mix(v.x), mix(v.y), mix(v.z), mix(s.x), mix(s.y), mix(s.z);
            if (!std::isfinite(w.at.x + w.at.y + w.at.z) || !std::isfinite(w.turn.x + w.turn.y + w.turn.z + w.turn.w) || !std::isfinite(length(v)) || !std::isfinite(length(s))) {
                r.wrong = std::format("step {}: body {} has a number that is not finite", step, id.slot);
                return;
            }
            if (w.at.y < -0.05 && w.at.y > -10 && std::abs(w.at.x) < kWide - 1 && std::abs(w.at.z) < kWide - 1) {
                r.wrong = std::format("step {}: body {} of {:.3g} kg is in the floor, {:.2f} m deep", step, id.slot, world_.mass(id), -w.at.y);
                return;
            }
            if (world_.asleep(id) && (length(v) > 0 || length(s) > 0) && ++ghosts_ > 3) {
                r.wrong = std::format("step {}: body {} sleeps with {} m/s", step, id.slot, length(v));
                return;
            }
        }
        const double now = energy(), most = std::ranges::max(had_);
        if (now > most * 1.02 + 0.02 * weight()) {
            r.wrong = std::format("step {}: {:.6g} J, and there were only {:.6g}", step, now, most);
        }
        had_[static_cast<std::size_t>(step) % had_.size()] = now;
    }
    double weight() const {
        double all = 0;
        for (const BodyId id : all_) {
            all += static_cast<double>(world_.mass(id)) * 9.81;
        }
        return all;
    }

    void look_how_deep(Result& r) {
        for (const World::Contact& c : world_.contacts()) {
            const BodyId a = world_.body_of(c.a), b = world_.body_of(c.b);
            if (length(world_.velocity(a) - world_.velocity(b)) > 0.5f) {
                continue;
            }
            for (int k = 0; k < c.count; ++k) {
                if (const float gap = c.point[static_cast<std::size_t>(k)].gap; gap < -0.05f) {
                    r.wrong = std::format("at the end {} ({:.3g} kg) and {} ({:.3g} kg) lie {:.1f} cm in each other", c.a, world_.mass(a), c.b, world_.mass(b), static_cast<double>(-gap) * 100);
                }
            }
        }
    }

    Dice dice_;
    World world_;
    std::vector<BodyId> all_;
    std::vector<JointId> joints_;
    std::array<double, 30> had_{};  // joules, in the last steps: contacts and joints are springs, and what they hold comes back
    int ghosts_ = 0;
    float fastest_ = 0, spins_ = 0;  // metres and radians a second
    bool fast_ = false, wide_sizes_ = false, joined_ = false, heavy_and_light_ = false;
};

std::uint64_t all_ends = 0;  // of all scenes that were played: the same number from every build and on every computer

std::string wrong_with(std::uint32_t seed, bool very_fast, Jobs& jobs) {
    Result alone = Scene(seed, very_fast).play(nullptr);
    all_ends = (all_ends ^ alone.state) * 0x100000001b3ULL;
    if (alone.wrong.empty() && Scene(seed, very_fast).play(&jobs).state != alone.state) {
        return "another end on 16 threads";
    }
    return alone.wrong;
}

}  // namespace

int main(int count, char** words) {
    Jobs jobs(16);
    if (count > 2) {
        int wrong = 0;
        for (int seed = std::atoi(words[1]); seed < std::atoi(words[2]); ++seed) {
            if (const std::string what = wrong_with(static_cast<std::uint32_t>(seed), count > 3, jobs); !what.empty()) {
                std::println("scene {}: {}", seed, what);
                ++wrong;
            }
        }
        std::println("{} of them are wrong; all ends together {:016x}", wrong, all_ends);
        return wrong > 0 ? 1 : 0;
    }
    const std::uint32_t scenes = kWatched ? 8 : 60;
    for (std::uint32_t seed = 0; seed < scenes; ++seed) {
        if (const std::string what = wrong_with(seed, false, jobs); !what.empty()) {
            std::println(stderr, "scene {}: {}", seed, what);
            return 1;
        }
    }
    std::println("{} scenes of {} steps: all good; all ends together {:016x}", scenes, kSteps, all_ends);
}
