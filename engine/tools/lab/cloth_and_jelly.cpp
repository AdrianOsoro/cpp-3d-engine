// What bends and wobbles: a flag, washing on a line, a cloth on a table, a net that catches what falls, and jelly. There are no cells.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <vector>

#include "engine/rigid/soft/soft_plans.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/coverings.hpp"
#include "engine/view/soft_look.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;

namespace {

constexpr float kStep = 1.0F / 60;
constexpr Colour kWood{120, 82, 52}, kMetal{190, 195, 205}, kRed{215, 60, 45}, kBlue{60, 105, 190}, kYellow{245, 195, 60};
constexpr float kPicture = 0.5F;  // metres of cloth that one picture covers

class ClothAndJelly final : public Scene {
public:
    explicit ClothAndJelly(Host& host) : painter_(host.painter()), jobs_(host.jobs()), bodies_(host.painter()) {
        build_ground();
        hang_flag();
        hang_washing();
        lay_table();
        stretch_net();
        drop_jelly();
    }
    ~ClothAndJelly() override {
        painter_.place_shapes({});
        for (const Shown& s : shown_) {
            painter_.forget_shape(s.shape);
        }
        painter_.forget_shape(floor_);
        painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
    }
    ClothAndJelly(const ClothAndJelly&) = delete;
    ClothAndJelly& operator=(const ClothAndJelly&) = delete;

    View view() const override { return {{0.5, 3.0, 8.7}, {0, 1.35, 0}}; }

    void step() override {
        for (Solid& s : solids_) {
            s.before = world_.where(s.id);
        }
        for (std::size_t i = 0; i < soft_.size(); ++i) {
            shown_[i].before.assign(soft_[i].points().begin(), soft_[i].points().end());
            shown_[i].origin = soft_[i].origin();
        }
        ++steps_;
        // Gusts: slow swells with quicker ones in them.
        const float t = static_cast<float>(steps_) * kStep, gust = 0.75F + 0.25F * std::sin(0.7F * t) + 0.15F * std::sin(2.3F * t + 1) + 0.08F * std::sin(5.9F * t);
        const Vec3 wind = Vec3{0.96F, 0.02F, 0.28F} * (wind_ * gust);
        rigid::act(world_, std::span(soft_).first(kInWind), kStep, wind, &jobs_);
        rigid::act(world_, std::span(soft_).subspan(kInWind), kStep, {}, &jobs_);
        world_.step(kStep, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        for (const Solid& s : solids_) {
            bodies_.draw(picture, s.solid, between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, false, s.name);
        }
        groups_.clear(), things_.clear(), names_.clear();
        things_.reserve(shown_.size() + 1), names_.reserve(shown_.size() + 1);
        const auto add = [&](ShapeHandle shape, Place at, const Surface& surface, std::uint32_t layer) {
            things_.push_back({placement({at, {}}, picture.camera.eye), surface});
            names_.push_back(1000 + things_.size());
            groups_.push_back({.shape = shape, .things = std::span(things_).last(1), .textures = textures_, .layer = layer, .who = std::span(names_).last(1), .reliefs = reliefs_});
        };
        add(floor_, {}, {.rough = 0.9F}, kPlanks);
        jobs_.for_each(shown_.size(), [&](std::size_t i) {
            Shown& s = shown_[i];
            const Vec3 moved = soft_[i].origin() - s.origin;
            s.between.clear();
            for (std::size_t k = 0; k < s.before.size(); ++k) {
                const Vec3 now = soft_[i].points()[k] + moved;
                s.between.push_back(s.before[k] + (now - s.before[k]) * static_cast<float>(share));
            }
            s.look.follow(s.between);
        });
        for (const Shown& s : shown_) {
            painter_.change_shape(s.shape, s.look.shape().corners);
            add(s.shape, s.origin, s.surface, s.layer);
        }
        bodies_.end(groups_);
    }

    void knobs(Knobs& knobs) override {
        knobs.heading("The wind");
        knobs.slide("metres a second", wind_, 0, 14);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const rigid::SoftBody& s : soft_) {
            for (const Vec3 p : s.points()) {
                all = mix(mix(mix(all, p.x), p.y), p.z);
            }
        }
        for (const Solid& s : solids_) {
            const Place at = world_.where(s.id).at;
            all = mix(mix(mix(all, at.x), at.y), at.z);
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < soft_.size(); ++i) {
            for (std::uint32_t k = 0; k < soft_[i].points().size(); ++k) {
                if (const Place at = soft_[i].at(k); !(at.y > -0.01) || !(at.y < 8)) {
                    return std::format("point {} of soft body {} is at a height of {:.3f}", k, i, at.y);
                }
            }
        }
        if (steps_ == kCalm) {
            for (const BodyId id : caught_) {
                if (const Place at = world_.where(id).at; at.y < 0.4 || at.y > 1.4) {
                    return std::format("the net did not hold what fell into it: it is at a height of {:.2f}", at.y);
                }
            }
            if (const double high = world_.where(on_table_).at.y; high < kTable + 0.1) {
                return std::format("the ball on the table is at a height of {:.2f}", high);
            }
        }
        return {};
    }

private:
    static constexpr int kCalm = 420;
    static constexpr std::size_t kInWind = 3;  // the first of them
    static constexpr float kTable = 0.78F;
    enum Layer : std::uint32_t { kPlanks, kWeave, kChecked, kSmooth };
    struct Solid {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
        std::uint64_t name;
    };
    struct Shown {
        SoftLook look;
        ShapeHandle shape;
        Surface surface;
        std::uint32_t layer;
        std::vector<Vec3> before;
        Place origin;
        std::vector<Vec3> between = {};
    };

    void build_ground() {
        const std::array<Covering, 4> all{make_planks(), make_weave(), make_checked(), make_level()};
        textures_ = painter_.keep_textures(std::array{all[0].image, all[1].image, all[2].image, all[3].image});
        reliefs_ = painter_.keep_reliefs(std::array{all[0].relief, all[1].relief, all[2].relief, all[3].relief});
        Triangles deck(1);
        deck.box(0, {-9, -0.3F, -5}, {9, 0, 5});
        floor_ = painter_.keep_shape(deck.shape(0));
        rigid::Setup s;
        s.density = 0, s.ground = deck.ground();
        world_.add(s);
    }
    BodyId fixed(Place low, Place high, Colour colour) {
        const Vec3 half = (high - low) * 0.5F;
        return put({.half = half}, {low + half, {}}, 0, colour);
    }
    // A round pole between two places.
    BodyId pole(Place from, Place to, float thick, Colour colour) {
        const Vec3 way = to - from;
        const float all = std::sqrt(dot(way, way));
        const Vec3 up{0, 1, 0}, axis = cross(up, way * (1 / all));
        const float side = std::sqrt(dot(axis, axis));
        const Quat turn = side < 1e-4F ? Quat{} : turn_about(axis * (1 / side), std::atan2(side, dot(up, way) / all));
        return put({.shape = rigid::Shape::capsule, .half = {thick, all / 2, 0}}, {from + way * 0.5F, turn}, 0, colour);
    }
    BodyId put(const rigid::Solid& solid, const Transform& where, float density, Colour colour) {
        rigid::Setup s{.solid = solid, .where = where};
        s.density = density;
        solids_.push_back({world_.add(s), solid, colour, where, solids_.size() + 1});
        return solids_.back().id;
    }
    rigid::SoftBody& show(const rigid::SoftPlan& plan, const Transform& where, const Surface& surface, std::uint32_t layer, SoftLookRules rules) {
        rigid::SoftBody& body = soft_.emplace_back(plan, where);
        SoftLook look(plan.skin, body.points(), std::move(rules));
        const ShapeHandle shape = painter_.keep_shape(look.shape());
        shown_.push_back({std::move(look), shape, surface, layer, {body.points().begin(), body.points().end()}, body.origin()});
        return body;
    }
    rigid::SoftBody& show_cloth(const rigid::ClothPlan& plan, const Transform& where, const Surface& surface, std::uint32_t layer, int parts = 16) {
        SoftLookRules rules{.thick = 0.006F, .texture = {}};
        rigid::SoftPlan all = rigid::cloth(plan);
        all.parts = parts;
        for (const Vec3 p : all.points) {
            rules.texture.push_back({p.x / kPicture, -p.y / kPicture});
        }
        return show(all, where, surface, layer, std::move(rules));
    }

    void hang_flag() {
        pole({-7.2, 0, -2.6}, {-7.2, 5.3, -2.6}, 0.05F, kMetal);
        rigid::SoftBody& flag = show_cloth({.wide = 2.4F, .high = 1.5F, .across = 32, .down = 20, .weighs = 0.12F, .stiff = 4000, .bends = 1e-4F}, {{-5.93, 4.45, -2.6}, {}}, {.red = 0.05F, .green = 0.16F, .blue = 0.55F}, kWeave);
        for (std::uint32_t row = 0; row <= 20; row += 5) {
            flag.hold(row * 33);
        }
    }
    void hang_washing() {
        for (const double x : {-4.4, 3.4}) {
            pole({x, 0, -3.6}, {x, 2.75, -3.6}, 0.05F, kWood);
        }
        pole({-4.4, 2.6, -3.6}, {3.4, 2.6, -3.6}, 0.012F, kMetal);
        const auto sheet = [&](double x, float wide, float high, const Surface& surface) {
            const int across = static_cast<int>(wide / 0.075F), down = static_cast<int>(high / 0.075F);
            rigid::SoftBody& one = show_cloth({.wide = wide, .high = high, .across = across, .down = down, .weighs = 0.18F, .stiff = 4000, .bends = 1.5e-4F}, {{x, 2.56 - high / 2, -3.6}, {}}, surface, kWeave);
            for (int i = 0; i <= across; i += across / 3) {
                one.hold(static_cast<std::uint32_t>(i));
            }
        };
        sheet(-2.4, 2.1F, 1.7F, {.red = 0.85F, .green = 0.84F, .blue = 0.8F});
        sheet(1.3, 1.8F, 1.5F, {.red = 0.8F, .green = 0.42F, .blue = 0.12F});
    }
    void lay_table() {
        fixed({-5.2, kTable - 0.05, 0.1}, {-3.6, kTable, 1.7}, kWood);
        for (const double x : {-5.05, -3.75}) {
            for (const double z : {0.25, 1.55}) {
                fixed({x - 0.04, 0, z - 0.04}, {x + 0.04, kTable - 0.05, z + 0.04}, kWood);
            }
        }
        show_cloth({.wide = 2.3F, .high = 2.3F, .across = 46, .down = 46, .weighs = 0.22F, .stiff = 4000, .bends = 2e-4F}, {{-4.4, kTable + 0.35, 0.9}, turn_about({0, 1, 0}, 0.35F) * turn_about({1, 0, 0}, -1.5707963F)}, {}, kChecked);
        on_table_ = put({.shape = rigid::Shape::ball, .half = {0.17F, 0, 0}}, {{-4.3, kTable + 1.2, 1}, {}}, 400, kYellow);
    }
    void stretch_net() {
        constexpr double kHigh = 1.25, kNear = 2.1, kFar = -0.5, kLeft = -1.7, kRight = 1.5;
        constexpr float kSlack = 1.1F;  // so much wider than the frame: it hangs through
        for (const double x : {kLeft, kRight}) {
            pole({x, kHigh, kFar}, {x, kHigh, kNear}, 0.04F, kMetal);
            for (const double z : {kFar, kNear}) {
                pole({x, 0, z}, {x, kHigh, z}, 0.04F, kMetal);
            }
        }
        for (const double z : {kFar, kNear}) {
            pole({kLeft, kHigh, z}, {kRight, kHigh, z}, 0.04F, kMetal);
        }
        rigid::SoftBody& net = show_cloth({.wide = kSlack * static_cast<float>(kRight - kLeft), .high = kSlack * static_cast<float>(kNear - kFar), .across = 40, .down = 30, .weighs = 0.5F, .stiff = 20000, .slants = 0.3F, .bends = 4e-4F},
                                          {{(kLeft + kRight) / 2, kHigh, (kNear + kFar) / 2}, turn_about({1, 0, 0}, -1.5707963F)}, {.red = 0.12F, .green = 0.42F, .blue = 0.36F}, kWeave, 32);
        for (std::uint32_t point = 0; point < 31 * 41; ++point) {
            const std::uint32_t row = point / 41, column = point % 41;
            if (row == 0 || row == 30 || column == 0 || column == 40) {
                net.hold(point), net.put(point, {kLeft + column * (kRight - kLeft) / 40, kHigh, kFar + row * (kNear - kFar) / 30});
            }
        }
        const auto fall = [&](const rigid::Solid& solid, Place at, float density, Colour colour) { caught_.push_back(put(solid, {at, turn_about({0, 0, 1}, 0.4F)}, density, colour)); };
        fall({.half = {0.24F, 0.24F, 0.24F}}, {-0.5, 2.0, 0.9}, 350, kWood);
        fall({.shape = rigid::Shape::ball, .half = {0.25F, 0, 0}}, {0.3, 2.6, 0.6}, 250, kRed);
        fall({.shape = rigid::Shape::ball, .half = {0.18F, 0, 0}}, {0.1, 3.3, 1.1}, 250, kBlue);
    }
    void drop_jelly() {
        constexpr float kPuts = 0.02F;  // what a point keeps from what it touches: the skin lies that far out
        const auto jelly = [&](rigid::SoftPlan plan, Place at, Quat turn, const Surface& surface) {
            plan.brakes = 0.012F, plan.friction = 1;
            show(plan, {at, turn}, surface, kSmooth, {.skin = kPuts, .texture = {}});
        };
        jelly(rigid::soft_box({0.45F, 0.45F, 0.45F}, {5, 5, 5}, 1000, 2.5e4F), {3.4, 0.8, 0.9}, turn_about({0, 1, 0}, 0.4F), {.red = 0.05F, .green = 0.5F, .blue = 0.12F, .rough = 0.12F});
        jelly(rigid::soft_box({0.36F, 0.3F, 0.36F}, {4, 4, 4}, 1000, 2e4F), {2.9, 1.1, 2.7}, turn_about({0, 1, 0}, -0.3F), {.red = 0.75F, .green = 0.05F, .blue = 0.1F, .rough = 0.12F});
        jelly(rigid::soft_ball(0.42F, 6, 300, 6e4F), {4.9, 2.2, 2.1}, {}, {.red = 0.85F, .green = 0.36F, .blue = 0.03F, .rough = 0.3F});
        put({.half = {0.3F, 0.14F, 0.2F}}, {{3.4, 1.45, 0.9}, turn_about({0, 1, 0}, 0.7F)}, 500, kWood);
    }

    Painter& painter_;
    Jobs& jobs_;
    Bodies bodies_;
    rigid::World world_;
    float wind_ = 5.5F;
    TextureHandle textures_{}, reliefs_{};
    ShapeHandle floor_{};
    std::vector<Solid> solids_;
    std::vector<rigid::SoftBody> soft_;
    std::vector<Shown> shown_;
    std::vector<ShapeThing> things_;
    std::vector<std::uint64_t> names_;
    std::vector<ShapeGroup> groups_;
    std::vector<BodyId> caught_;
    BodyId on_table_;
    int steps_ = 0;
};

const SceneEntry kEntry{"Cloth and jelly", "Cloth and jelly bend like the true thing and push back: the flag and the washing swell in the wind, the net sags under what falls into it, the cloth lies in folds round the table, and the jelly carries a crate and wobbles.",
                        [](Host& host) { return std::make_unique<ClothAndJelly>(host); }};

}  // namespace

}  // namespace lab
