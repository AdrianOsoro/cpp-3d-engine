// Thirty who want to the other side of a wall, half of them each way, where there are no cells. Each finds a way over whatever ground there is, all keep
// out of each other's way, and in the middle of it the near gate falls shut: who is on the way to it turns round and takes another.
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "engine/minds/keep_apart.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/rigid/people/way_map.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/checkered_land.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kHalf = 20;  // metres: half the land's size
constexpr float kSeconds = 1.0F / 60;
constexpr int kEachSide = 15, kShuts = 480, kEnd = 3300;  // steps
constexpr std::size_t kPlaces = 60, kForOne = 30;         // new places that all searches together look at in a step, and what making one way out of them counts
constexpr Vec3 kGateLow{-0.4F, 0, 4}, kGateHigh{0.4F, 2.6F, 7};

float land(float x, float z) { return 0.35F * std::max(0.0F, std::sin(x * 0.33F) * std::cos(z * 0.27F)) * std::clamp(std::abs(x) - 2, 0.0F, 3.0F); }

class Crossing final : public Scene {
public:
    explicit Crossing(Host& host) : jobs_(host.jobs()), painter_(host.painter()), bodies_(host.painter()) {
        constexpr Colour kStone{176, 170, 160}, kRock{128, 124, 118}, kWood{178, 128, 78};
        block({-0.4F, 0, -kHalf}, {0.4F, 2.6F, -8}, kStone);  // the wall, with gates at z = -7 and z = 5.5
        block({-0.4F, 0, -6}, {0.4F, 2.6F, 4}, kStone);
        block({-0.4F, 0, 7}, {0.4F, 2.6F, kHalf}, kStone);
        for (int i = 0; i < 9; ++i) {  // steps over it, up and down
            const float x = -4.75F + static_cast<float>(i) * 0.45F, high = static_cast<float>(i + 1) * 0.3F;
            block({x, 0, -2.2F}, {x + 0.45F, high, 0.2F}, kWood);
            block({-x - 0.45F, 0, -2.2F}, {-x, high, 0.2F}, kWood);
        }
        block({-0.7F, 2.6F, -2.2F}, {0.7F, 2.7F, 0.2F}, kWood);
        for (const float z : {-2.25F, 0.25F}) {  // railings, or whoever steps aside falls off
            for (const float side : {-1.0F, 1.0F}) {
                const float slant = std::atan2(0.3F, 0.45F) * -side;
                rigid::Setup s{.solid = {.half = {2.5F, 0.35F, 0.04F}}, .where = {{static_cast<double>(side) * 2.75, 1.95, static_cast<double>(z)}, turn_about({0, 0, 1}, slant)}};
                s.density = 0;
                put(s, kWood);
            }
            block({-0.75F, 2.95F, z - 0.04F}, {0.75F, 3.7F, z + 0.04F}, kWood);
        }
        for (const std::array<float, 5>& rock : {std::array{-8.0F, 3.0F, 1.6F, 1.0F, 0.4F}, {-6.0F, -8.5F, 1.2F, 1.4F, 1.1F}, {-11.0F, -4.0F, 1.3F, 0.9F, -0.5F}, {6.5F, 6.5F, 1.4F, 1.2F, 0.8F}, {8.0F, -3.5F, 1.7F, 1.1F, -0.3F}, {5.0F, -9.5F, 1.0F, 1.0F, 0.2F}, {11.5F, 2.0F, 1.2F, 1.3F, 1.3F}}) {
            rigid::Setup s{.solid = {.half = {rock[2], rock[3], rock[2] * 0.7F}}, .where = {Place{} + Vec3{rock[0], land(rock[0], rock[1]) + rock[3] * 0.4F, rock[1]}, turn_about({0, 1, 0}, rock[4]) * turn_about({1, 0, 0}, 0.2F)}};
            s.density = 0;
            put(s, kRock);
        }
        for (int i = 0; i < 2 * kEachSide; ++i) {
            const bool west = i % 2 == 0;
            const int row = i / 2 / 8, in_row = i / 2 % 8;
            const float x = 14 + static_cast<float>(row) * 1.6F, z = static_cast<float>(in_row) * 2.2F - 7.7F;
            const Place here = on_land(west ? -x : x, z), there = on_land(west ? x : -x, -z);
            people_.push_back({.walker = rigid::Walker(here), .colour = west ? Colour{255, 150, 60} : Colour{80, 160, 255}, .before = here, .goal = there, .way = {}, .on = {}});
            row_.push_back(static_cast<std::size_t>(i));
        }
    }

    View view() const override { return {{12, 15, 21}, {0, 0, 0.5}}; }

    void step() override {
        if (++steps_ == kShuts) {
            block(kGateLow, kGateHigh, {190, 60, 50});
            map_.forget(Place{} + (kGateLow + kGateHigh) * 0.5F, 2);
            searches_ = false;  // what is being searched has seen the gate open
            for (std::size_t i = 0; i < people_.size(); ++i) {  // whose way led through it asks again
                Person& p = people_[i];
                if (leads_through_gate(p) && !p.asks) {
                    ask(i);
                }
            }
        }
        find_ways();
        walk();
        world_.step(kSeconds, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, world_.where(s.id), s.colour, false, ++who);
        }
        for (const Person& p : people_) {
            const Transform feet = between({p.before, {}}, {p.walker.feet(), {}}, static_cast<float>(share));
            bodies_.draw(picture, kBody, {feet.at + Vec3{0, 0.9F, 0}, {}}, p.colour, false, ++who);
            if (shows_ways_) {
                draw_way(picture, p, feet.at);
            }
        }
        bodies_.end(land_.seen_from(picture.camera.eye));
    }
    void knobs(Knobs& knobs) override { knobs.tick("the ways", shows_ways_); }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Person& p : people_) {
            const Place at = p.walker.feet();
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < people_.size(); ++i) {
            const Place at = people_[i].walker.feet();
            if (at.y < static_cast<double>(land(static_cast<float>(at.x), static_cast<float>(at.z))) - 0.05) {
                return std::format("{} is in the ground", i);
            }
            for (std::size_t j = 0; j < i; ++j) {
                const Vec3 apart = at - people_[j].walker.feet();
                if (std::abs(apart.y) < 1 && std::hypot(apart.x, apart.z) < 0.5F) {
                    return std::format("{} and {} walk into each other in step {}", j, i, steps_);
                }
            }
            if (steps_ == kEnd && !people_[i].there()) {
                return std::format("{} is still on the way at {:.1f}, {:.1f}", i, at.x, at.z);
            }
        }
        return {};
    }

private:
    static constexpr rigid::Solid kBody{.shape = rigid::Shape::capsule, .half = {0.3F, 0.6F, 0}};
    struct Shown {
        rigid::BodyId id;
        rigid::Solid solid;
        Colour colour;
    };
    struct Person {
        rigid::Walker walker;
        Colour colour;
        Place before, goal;
        rigid::Way way;
        rigid::OnTheWay on;
        bool asks = true;

        bool there() const { return way.arrives && on.done(way); }
    };

    static Place on_land(float x, float z) { return Place{} + Vec3{x, land(x, z) + 0.02F, z}; }

    void ask(std::size_t who) {
        people_[who].asks = true, people_[who].way = {};
        row_.push_back(who);
    }
    static bool leads_through_gate(const Person& p) {
        for (std::size_t i = std::max<std::size_t>(p.on.next, 1); i < p.way.points.size(); ++i) {
            const Place a = p.way.points[i - 1], b = p.way.points[i];
            if ((a.x < 0) != (b.x < 0)) {
                const double z = a.z + (b.z - a.z) * (a.x / (a.x - b.x));
                return z > static_cast<double>(kGateLow.z) && z < static_cast<double>(kGateHigh.z);
            }
        }
        return false;
    }

    // One search after another, and never more than so many places in a step.
    void find_ways() {
        std::size_t left = kPlaces;
        while (left > 0 && !row_.empty()) {
            Person& p = people_[row_.front()];
            if (!searches_ && !(searches_ = map_.begin(world_, p.walker.feet(), p.goal))) {
                std::rotate(row_.begin(), row_.begin() + 1, row_.end());  // in the air or in a throng: later
                return;
            }
            const std::size_t before = map_.known();
            if (map_.go_on(world_, left) == SearchEnd::searching) {
                return;
            }
            left -= std::min(left, map_.known() - before + kForOne);
            p.way = map_.way(world_), p.on = {}, p.asks = false;
            row_.pop_front();
            searches_ = false;
        }
    }

    void walk() {
        passers_.clear();
        for (std::size_t i = 0; i < people_.size(); ++i) {
            Person& p = people_[i];
            const float pace = 1.3F + 0.05F * static_cast<float>(i % 7);
            const Vec3 wished = p.asks ? Vec3{} : rigid::wish_along(p.way, p.on, p.walker, pace, kSeconds).velocity;
            if (p.on.stuck() && !p.asks) {
                ask(i);
            }
            const Vec3 now = p.walker.velocity();
            passers_.push_back({.at = p.walker.feet(), .velocity = {now.x, now.z}, .wished = {wished.x, wished.z}, .fastest = pace * 1.2F});
        }
        keep_apart(passers_, {}, kSeconds, jobs_, speeds_);
        for (std::size_t i = 0; i < people_.size(); ++i) {
            Person& p = people_[i];
            p.before = p.walker.feet();
            p.walker.step(world_, {.velocity = {speeds_[i].x, 0, speeds_[i].z}}, kSeconds);
        }
    }

    static void draw_way(Picture& picture, const Person& p, Place from) {
        constexpr Vec3 kUp{0, 0.15F, 0};
        for (std::size_t i = p.on.next; i < p.way.points.size(); ++i) {
            picture.lines.line(from + kUp, p.way.points[i] + kUp, p.colour);
            from = p.way.points[i];
        }
        if (!p.there()) {
            picture.lines.cross(p.goal + kUp, 0.4, p.colour);
        }
    }

    void block(Vec3 low, Vec3 high, Colour colour) {
        rigid::Setup s{.solid = {.half = (high - low) * 0.5F}, .where = {Place{} + (low + high) * 0.5F, {}}};
        s.density = 0;
        put(s, colour);
    }
    void put(const rigid::Setup& setup, Colour colour) { shown_.push_back({world_.add(setup), setup.solid, colour}); }

    Jobs& jobs_;
    Painter& painter_;
    Bodies bodies_;
    rigid::World world_;
    rigid::WayMap map_{{.net = 0.4F, .farthest_fall = 0}};
    CheckeredLand land_{painter_, world_, kHalf, land};
    std::vector<Shown> shown_;
    std::vector<Person> people_;
    std::deque<std::size_t> row_;  // who waits for a way
    std::vector<Passer> passers_;
    std::vector<Vec2> speeds_;
    bool searches_ = false, shows_ways_ = true;
    int steps_ = 0;
};

const SceneEntry kEntry{"Crossing", "Two crowds that want through a wall, without cells. The lines are the ways they found: through both gates and over the steps. When the red gate falls shut, those on their way to it take another. Nobody walks into anybody.",
                        [](Host& host) { return std::make_unique<Crossing>(host); }};

}  // namespace

}  // namespace lab
