// Things of different weight fall into a pool and float as deep as their weight says; a raft leans under its load, and a canal carries crates along.
// There are no cells.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "engine/rigid/effects/pool.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/view/water.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;

namespace {

constexpr float kStep = 1.0F / 60, kFlow = 1.6F;
constexpr Colour kStone{150, 150, 158}, kFloor{215, 225, 222}, kFoam{240, 238, 228}, kPine{222, 170, 105}, kOak{140, 92, 58}, kIce{170, 205, 235}, kIron{95, 100, 112}, kRed{235, 90, 75}, kYellow{250, 205, 80};

class Floating final : public Scene {
public:
    explicit Floating(Host& host) : painter_(host.painter()), jobs_(host.jobs()), bodies_(host.painter()) {
        build_basins();
        const auto crate = [&](double x, double z, float half, float density, Colour colour) { drop({.half = {half, half, half}}, {x, 1.5 + 0.35 * (x + 7), z}, density, colour, {0.2F, 0.1F, 0.3F}); };
        crate(-6.6, 1.2, 0.45F, 60, kFoam), crate(-5.1, 1.2, 0.45F, 350, kPine), crate(-3.6, 1.2, 0.45F, 700, kOak), crate(-2.1, 1.2, 0.45F, 917, kIce), crate(-0.6, 1.2, 0.45F, 2600, kIron);
        for (int i = 0; i < 4; ++i) {
            drop({.shape = rigid::Shape::ball, .half = {0.35F, 0, 0}}, {-6.5 + i * 1.3, 4 + i * 0.5, 3.6}, 40 + 300 * static_cast<float>(i), i % 2 == 0 ? kRed : kYellow, {});
        }
        drop({.shape = rigid::Shape::capsule, .half = {0.22F, 1, 0}}, {-1.2, 4.5, 3.4}, 500, kOak, {0.3F, 0, 0.2F});
        drop({.half = {0.3F, 0.3F, 1.4F}}, {0.7, 3, 3.2}, 500, kPine, {0, 0, 0.06F});  // turns until an edge points down
        raft_ = drop({.half = {1.8F, 0.18F, 1.3F}}, {4.2, 0.1, 2.2}, 350, kPine, {});
        load_ = drop({.half = {0.4F, 0.4F, 0.4F}}, {5.1, 0.75, 2.2}, 700, kOak, {});
        for (int i = 0; i < 4; ++i) {
            canal_.push_back(drop({.half = {0.4F, 0.3F, 0.4F}}, {-7 + i * 3.6, 0.6, -3.6}, 200 + 200 * static_cast<float>(i), std::array{kFoam, kPine, kOak, kIce}[static_cast<std::size_t>(i)], {}));
        }
        painter_.use_waters(std::array{Water{.red = 0.015F, .green = 0.11F, .blue = 0.12F, .sees = 7, .rough = 0.05F, .wind_east = 1.2F, .wind_south = 0.5F},
                                       Water{.red = 0.015F, .green = 0.11F, .blue = 0.12F, .sees = 7, .rough = 0.08F, .wind_east = 4, .wind_south = 0}});
    }
    ~Floating() override { painter_.use_waters({}); }
    Floating(const Floating&) = delete;
    Floating& operator=(const Floating&) = delete;

    View view() const override { return {{-1.2, 7.4, 10.6}, {-0.4, -1.1, 0.2}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        for (BodyId& id : canal_) {
            if (world_.where(id).at.x > 7.2) {  // round again
                id = send_back(id);
            }
        }
        ++steps_;
        for (rigid::Pool* pool : {&pool_, &river_}) {
            pool->act(world_, kStep);
            for (const rigid::Wet& wet : pool->wet()) {
                splash(wet);
            }
        }
        std::erase_if(splashes_, [&](const Splash& s) { return steps_ - s.when > kSplash; });
        world_.step(kStep, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, s.name);
        }
        bodies_.end();
        picture.waters.push_back({{-8, 0, -0.5}, {0, 0, 5.5}, {16, 0, 0}, 1});
        picture.waters.push_back({{-8, 0, -4.6}, {0, 0, 2}, {16, 0, 0}, 2});
        picture.seconds = (static_cast<double>(steps_) - 1 + share) * static_cast<double>(kStep);
        for (const Splash& s : splashes_) {
            draw_splash(picture, s, (static_cast<float>(steps_ - s.when) - 1 + static_cast<float>(share)) * kStep);
        }
    }

    void knobs(Knobs& knobs) override {
        knobs.heading("The water of the canal");
        if (knobs.slide("flow", flow_, 0, 5)) {
            rigid::PoolSetup setup = river_.setup();
            setup.flow = {flow_, 0, 0};
            river_.change(setup);
        }
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Shown& s : shown_) {
            const Place at = world_.where(s.id).at;
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }

    std::string wrong() const override {
        if (steps_ != kCalm) {
            return {};
        }
        for (const Shown& s : shown_) {
            if (s.density == 0 || s.id == raft_ || s.id == load_ || std::ranges::find(canal_, s.id) != canal_.end()) {
                continue;
            }
            const Transform& at = world_.where(s.id);
            const float under = rigid::under(s.solid, at.turn, -static_cast<float>(at.at.y)).volume / rigid::volume(s.solid), wanted = std::min(s.density / 1000, 1.0F);
            if (std::abs(under - wanted) > 0.06F) {
                return std::format("of a body of {} kg a cubic metre {:.2f} is under water", s.density, under);
            }
            if (s.density > 1000 && at.at.y > -kDeep + 0.6) {
                return "the iron crate does not lie on the bottom";
            }
        }
        const float leans = turned(world_.where(raft_).turn, {1, 0, 0}).y;
        return leans < -0.02F && leans > -0.3F ? std::string{} : std::format("the raft leans by {:.3f}", leans);
    }

private:
    static constexpr int kSplash = 50, kCalm = 900;
    static constexpr double kDeep = 2.4;
    struct Shown {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
        std::uint64_t name;
        float density;
        bool was_wet = false;
    };
    struct Splash {
        Place at;
        float size;
        int when;
    };

    void build_basins() {
        const auto fixed = [&](Place low, Place high, Colour colour) {
            const Vec3 half = (high - low) * 0.5F;
            rigid::Setup s{.solid = {.half = half}, .where = {low + half, {}}};
            s.density = 0;
            shown_.push_back({world_.add(s), s.solid, colour, s.where, ++names_, 0});
        };
        fixed({-14, -kDeep - 0.4, -9}, {14, -kDeep, 10}, kFloor);
        fixed({-14, -kDeep, 5}, {14, 0.25, 10}, kStone), fixed({-14, -kDeep, -9}, {14, 0.25, -4.6}, kStone);  // before the pool and behind the canal
        fixed({-14, -kDeep, -4.6}, {-8, 0.25, 5}, kStone), fixed({8, -kDeep, -4.6}, {14, 0.25, 5}, kStone);
        fixed({-8, -kDeep, -2.6}, {8, 0.25, -0.5}, kStone);  // between the two
    }
    BodyId drop(const rigid::Solid& solid, Place at, float density, Colour colour, Vec3 turn) {
        rigid::Setup s{.solid = solid, .where = {at, turn_about({1, 0, 0}, turn.x) * turn_about({0, 1, 0}, turn.y) * turn_about({0, 0, 1}, turn.z)}};
        s.density = density;
        shown_.push_back({world_.add(s), solid, colour, s.where, ++names_, density});
        return shown_.back().id;
    }
    BodyId send_back(BodyId id) {
        const auto old = std::ranges::find(shown_, id, &Shown::id);
        const Shown was = *old;
        shown_.erase(old);
        world_.remove(id);
        return drop(was.solid, {-7.3, 0.6, -3.6}, was.density, was.colour, {});
    }
    void splash(const rigid::Wet& wet) {
        const auto who = std::ranges::find(shown_, wet.body, &Shown::id);
        if (!who->was_wet && wet.past.y < -1.5F) {
            const Place at = world_.where(wet.body).at;
            splashes_.push_back({{at.x, 0, at.z}, 0.12F * -wet.past.y * std::cbrt(rigid::volume(who->solid)), steps_});
        }
        who->was_wet = true;
    }
    // Drops that fly up and out and fall back, and a little spray that hangs over the place.
    static void draw_splash(Picture& picture, const Splash& s, float seconds) {
        constexpr int kDrops = 90, kSpray = 7;
        const auto chance = [&](int i, int which) {  // 0 to 1, by itself for each drop
            const float x = std::sin(static_cast<float>(i) * 12.9898F + static_cast<float>(which) * 78.233F) * 43758.547F;
            return x - std::floor(x);
        };
        const float left = std::max(1 - seconds / (kSplash * kStep), 0.0F);
        for (int i = 0; i < kDrops; ++i) {
            const float round = 2 * std::numbers::pi_v<float> * chance(i, 0), fast = (1 + 2.6F * chance(i, 1)) * std::sqrt(s.size), steep = 0.45F + 0.5F * chance(i, 2);
            const float out = s.size * 0.5F + fast * (1 - steep) * 1.4F * seconds, up = fast * steep * 1.7F * seconds - 4.9F * seconds * seconds;
            if (up > 0) {
                picture.puffs.push_back({.at = s.at + Vec3{std::cos(round) * out, up, std::sin(round) * out}, .size = 0.012F + 0.03F * s.size * chance(i, 3), .colour = {0.85F, 0.9F, 0.92F}, .thick = 2, .ragged = 0});
            }
        }
        for (int i = 0; i < kSpray; ++i) {
            const float round = 2 * std::numbers::pi_v<float> * chance(i, 4), out = s.size * (0.3F + 0.8F * seconds);
            picture.puffs.push_back({.at = s.at + Vec3{std::cos(round) * out, s.size * 0.15F, std::sin(round) * out}, .size = s.size * (0.4F + 0.9F * seconds), .colour = {0.8F, 0.85F, 0.88F},
                                     .thick = 0.45F * left * left * std::min(seconds * 20, 1.0F), .ragged = 0.8F, .seed = static_cast<float>(i) * 1.7F});
        }
    }

    Painter& painter_;
    Jobs& jobs_;
    Bodies bodies_;
    rigid::World world_;
    rigid::Pool pool_{{.low = {-8, -kDeep - 0.2, -0.5}, .high = {8, 0, 5}}}, river_{{.low = {-8, -kDeep - 0.2, -4.6}, .high = {8, 0, -2.6}, .flow = {kFlow, 0, 0}}};
    float flow_ = kFlow;
    std::vector<Shown> shown_;
    std::vector<BodyId> canal_;
    std::vector<Splash> splashes_;
    BodyId raft_, load_;
    std::uint64_t names_ = 0;
    int steps_ = 0;
};

const SceneEntry kEntry{"Floating", "What weighs less than water floats, and as deep as its weight says: from foam to ice, of which nine tenths are under water. Iron sinks. The square log turns onto its edge by itself, the raft leans under its load, and the canal behind carries crates along.",
                        [](Host& host) { return std::make_unique<Floating>(host); }};

}  // namespace

}  // namespace lab
