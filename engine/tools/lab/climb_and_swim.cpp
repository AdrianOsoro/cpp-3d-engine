// A course without cells for everything that legs can do: under a low roof, up a ladder, down with a lift, round on a turntable and through a pool. Three
// go round it, and whoever wants to takes over the red one.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/rigid/effects/pool.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/tools/lab/person.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/coverings.hpp"
#include "engine/view/water.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;

namespace {

constexpr float kStep = 1.0F / 60, kPace = 1.9F;
constexpr float kBack = -3, kFront = 5;                         // the z of the way there, and of the way back through the pool
constexpr float kTowerWest = -1.5F, kTowerEast = 2.5F, kTowerHigh = 4;
constexpr float kPoolWest = -6, kPoolEast = 5, kPoolBack = 3, kPoolFront = 7, kPoolDeep = 2.4F, kWater = -0.15F;
constexpr float kLiftX = kTowerEast + 1.05F, kLiftHigh = 0.1F;  // half its floor
constexpr Vec3 kTable{8.4F, 0.13F, 1};
constexpr std::size_t kPeople = 3;

enum Kind : std::size_t { kPaving, kBrick, kTile, kWood, kKinds };

Triangles make_course() {
    Triangles all(kKinds);
    constexpr float kWest = -14, kEast = 14, kNorth = -9, kSouth = 11, kUnder = -kPoolDeep - 0.3F;
    all.box(kPaving, {kWest, kUnder, kNorth}, {kEast, 0, kPoolBack}), all.box(kPaving, {kWest, kUnder, kPoolFront}, {kEast, 0, kSouth});
    all.box(kPaving, {kWest, kUnder, kPoolBack}, {kPoolWest, 0, kPoolFront}), all.box(kPaving, {kPoolEast, kUnder, kPoolBack}, {kEast, 0, kPoolFront});
    all.box(kTile, {kPoolWest, kUnder, kPoolBack}, {kPoolEast, -kPoolDeep, kPoolFront});
    constexpr float kLined = 0.04F, kRim = 0.25F, kOver = 0.03F;  // the pool's walls, and a rim of wood round it
    all.box(kTile, {kPoolWest, -kPoolDeep, kPoolBack}, {kPoolEast, -0.001F, kPoolBack + kLined}), all.box(kTile, {kPoolWest, -kPoolDeep, kPoolFront - kLined}, {kPoolEast, -0.001F, kPoolFront});
    all.box(kTile, {kPoolWest, -kPoolDeep, kPoolBack}, {kPoolWest + kLined, -0.001F, kPoolFront}), all.box(kTile, {kPoolEast - kLined, -kPoolDeep, kPoolBack}, {kPoolEast, -0.001F, kPoolFront});
    constexpr float kIn = kLined + 0.02F;  // the rim covers the edge of the tiles
    all.box(kWood, {kPoolWest - kRim, -0.1F, kPoolBack - kRim}, {kPoolEast + kRim, kOver, kPoolBack + kIn}), all.box(kWood, {kPoolWest - kRim, -0.1F, kPoolFront - kIn}, {kPoolEast + kRim, kOver, kPoolFront + kRim});
    all.box(kWood, {kPoolWest - kRim, -0.1F, kPoolBack + kIn}, {kPoolWest + kIn, kOver, kPoolFront - kIn}), all.box(kWood, {kPoolEast - kIn, -0.1F, kPoolBack + kIn}, {kPoolEast + kRim, kOver, kPoolFront - kIn});

    all.box(kBrick, {kTowerWest, 0, kBack - 2}, {kTowerEast, kTowerHigh, kBack + 2});
    constexpr float kLow = 1.3F, kFrom = -8, kTo = -4.8F;  // the roof that is too low to stand under
    all.box(kWood, {kFrom - 0.1F, kLow, kBack - 1.3F}, {kTo + 0.1F, kLow + 0.14F, kBack + 1.3F});
    all.box(kBrick, {kFrom, 0, kBack - 1.25F}, {kTo, kLow, kBack - 1});
    for (const float x : {kFrom, (kFrom + kTo) / 2 - 0.06F, kTo - 0.12F}) {
        all.box(kWood, {x, 0, kBack + 1.1F}, {x + 0.12F, kLow, kBack + 1.22F});
    }
    return all;
}

struct Way {  // from place to place
    enum Waits : std::uint8_t { no, for_lift_up, for_lift_down, turning } waits = no;
    Vec3 to;
    bool low = false;
};
constexpr std::array kCourse{
    Way{.to = {-9, 0, kBack}}, Way{.to = {-4.2F, 0, kBack}, .low = true}, Way{.to = {kTowerWest + 1, kTowerHigh, kBack}},
    Way{.waits = Way::for_lift_up, .to = {kTowerEast - 0.7F, kTowerHigh, kBack}}, Way{.waits = Way::for_lift_down, .to = {kLiftX, kTowerHigh, kBack}}, Way{.to = {kLiftX + 2.6F, 0, kBack}},
    Way{.waits = Way::turning, .to = {kTable.x, 0.2F, kTable.z}}, Way{.to = {kPoolEast + 1.4F, 0, kFront}}, Way{.to = {kPoolWest - 1.5F, 0, kFront}}, Way{.to = {-11, 0, kFront - 3}}};

class ClimbAndSwim final : public Scene {
public:
    explicit ClimbAndSwim(Host& host) : painter_(host.painter()), jobs_(host.jobs()), bodies_(painter_) {
        const std::array<Covering, kKinds> looks{make_concrete(), make_bricks(), make_tiles(), make_planks()};
        textures_ = painter_.keep_textures(std::array{looks[0].image, looks[1].image, looks[2].image, looks[3].image});
        reliefs_ = painter_.keep_reliefs(std::array{looks[0].relief, looks[1].relief, looks[2].relief, looks[3].relief});
        const Triangles course = make_course();
        for (std::size_t kind = 0; kind < kKinds; ++kind) {
            shapes_[kind] = painter_.keep_shape(course.shape(kind));
        }
        rigid::Setup ground;
        ground.ground = course.ground(), ground.density = 0;
        const BodyId land = world_.add(ground);
        rigid::Setup lift{.solid = {.half = {1, kLiftHigh, 1}}, .where = {{kLiftX, kLiftHigh + 0.02, kBack}, {}}, .density = 300};
        lift_ = add(lift, {196, 160, 60});
        lift_drive_ = world_.connect({.kind = rigid::JointKind::slider, .a = land, .b = lift_, .at = lift.where.at, .axis = {0, 1, 0}, .low = 0, .high = kTowerHigh - 2 * kLiftHigh - 0.02F, .motor = {.speed = -kLiftFast, .strength = kLiftStrong}});
        rigid::Setup table{.solid = {.half = {1.7F, 0.09F, 1.7F}}, .where = {Place{} + kTable, {}}, .density = 400};
        world_.connect({.kind = rigid::JointKind::hinge, .a = land, .b = add(table, {120, 150, 190}), .at = table.where.at, .axis = {0, 1, 0}, .motor = {.speed = 0.7F, .strength = 20'000}});
        constexpr std::array<Colour, kPeople> kShirts{{{230, 74, 60}, {245, 196, 66}, {84, 150, 235}}};
        constexpr std::array<Place, kPeople> kStarts{{{-9.5, 0.01, kBack}, {5.8, 0.01, 4.4}, {-0.4, kTowerHigh + 0.01, kBack - 0.7}}};
        constexpr std::array<std::size_t, kPeople> kNext{1, 8, 3};
        for (std::size_t i = 0; i < kPeople; ++i) {
            people_.push_back({.walker = rigid::Walker(kStarts[i]), .shirt = kShirts[i], .aside = 0.6F * (static_cast<float>(i) - 1), .next = kNext[i], .before = kStarts[i]});
        }
        people_[0].aside = 0;
        painter_.use_waters(std::array{Water{.red = 0.012F, .green = 0.12F, .blue = 0.14F, .sees = 9, .rough = 0.05F, .wind_east = 1.2F, .wind_south = 0.5F}});
    }
    ~ClimbAndSwim() override {
        painter_.use_waters({}), painter_.place_shapes({});
        for (const ShapeHandle shape : shapes_) {
            painter_.forget_shape(shape);
        }
        painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
    }
    ClimbAndSwim(const ClimbAndSwim&) = delete;
    ClimbAndSwim& operator=(const ClimbAndSwim&) = delete;

    View view() const override { return {{-9.4, 7.4, 14.4}, {-0.3, 0.3, 0.6}}; }
    std::optional<View> seat(double share) const override {
        const Walk& mine = people_[0];
        const Place at = between({mine.before, {}}, {mine.walker.feet(), {}}, static_cast<float>(share)).at;
        return View{at + looks_ * -4.6F + Vec3{0, 2.6F, 0}, at + looks_ * 2 + Vec3{0, 0.9F, 0}};
    }
    void steer(const Actions& actions, bool up, bool down) override {
        looks_ = turned(turn_about({0, 1, 0}, -actions.turn_right - actions.right * 0.02F), looks_);  // whoever goes aside turns a little that way
        const Vec3 right{-looks_.z, 0, looks_.x};
        by_hand_ = rigid::WalkerWish{.velocity = (looks_ * actions.forward + right * actions.right) * 2.6F, .jump = up ? 0.9F : 0, .up = (up ? 1.0F : 0.0F) - (down ? 1.0F : 0.0F), .crouch = down};
    }

    void step() override {
        for (Moving& m : moving_) {
            m.before = world_.where(m.id);
        }
        const int part = steps_ % (2 * kLiftWaits);
        if (part == 0 || part == kLiftWaits) {
            world_.set_motor(lift_drive_, {.speed = part == 0 ? kLiftFast : -kLiftFast, .strength = kLiftStrong});
        }
        ++steps_;
        for (Walk& w : people_) {
            const bool mine = &w == &people_[0] && by_hand_;
            w.before = w.walker.feet();
            w.gone_before = w.gone;
            const rigid::WalkerWish wish = mine ? *by_hand_ : along_course(w);
            // On a ladder it takes the ladder's middle.
            w.walker.step(world_, wish, kStep, {.ladders = {&kLadder, 1}, .water = &kPool});
            const Vec3 went = w.walker.feet() - w.before;
            const Vec3 own = w.walker.climbs() || w.walker.swims() ? w.walker.velocity() : wish.velocity;
            w.fast += (length(own) - w.fast) * 0.15F;
            w.gone += w.walker.climbs() ? went.y : w.walker.swims() ? std::max(length(own), 0.35F) * kStep : length(own) * kStep;
            const Vec3 to = w.walker.climbs() ? kLadder.out * -1 : Vec3{wish.velocity.x, 0, wish.velocity.z};
            w.ahead_before = w.ahead;
            if (dot(to, to) > 0.01F) {
                w.ahead = unit(w.ahead + (unit(to) - w.ahead) * 0.16F + Vec3{1e-4F, 0, 0});
            }
            w.height_before = w.height;
            w.height += (w.walker.height() - w.height) * 0.2F;
            w.crouched = w.crouched || w.walker.height() < 1.2F, w.climbed = w.climbed || w.walker.climbs(), w.swam = w.swam || w.walker.swims();
        }
        by_hand_.reset();
        world_.step(kStep, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        const auto part = static_cast<float>(share);
        const std::array<Surface, kKinds> surfaces{{{.red = 0.62F, .green = 0.61F, .blue = 0.58F, .rough = 0.95F}, {.red = 0.9F, .green = 0.86F, .blue = 0.8F, .rough = 0.9F},
                                                    {.red = 0.75F, .green = 0.95F, .blue = 1, .rough = 0.3F}, {.red = 0.95F, .green = 0.88F, .blue = 0.78F, .rough = 0.7F}}};
        std::vector<ShapeGroup> groups;
        for (std::size_t kind = 0; kind < kKinds; ++kind) {
            things_[kind] = {placement(Transform{}, picture.camera.eye), surfaces[kind]};
            groups.push_back({.shape = shapes_[kind], .things = {&things_[kind], 1}, .textures = textures_, .layer = static_cast<std::uint32_t>(kind), .reliefs = reliefs_});
        }
        bodies_.begin();
        std::uint64_t who = 1;
        for (const Moving& m : moving_) {
            bodies_.draw(picture, m.solid, between(m.before, world_.where(m.id), part), m.colour, false, who++);
        }
        draw_ironwork(picture, who);
        for (const Walk& w : people_) {
            const rigid::Walker& walker = w.walker;
            const Gait gait = walker.climbs() ? Gait::climbs : walker.swims() ? Gait::swims : walker.on_ground() ? Gait::walks : Gait::falls;
            lab::draw(bodies_, picture, {.feet = between({w.before, {}}, {walker.feet(), {}}, part).at, .height = w.height_before + (w.height - w.height_before) * part, .ahead = unit(w.ahead_before + (w.ahead - w.ahead_before) * part),
                                         .gait = gait, .gone = w.gone_before + (w.gone - w.gone_before) * part, .fast = w.fast, .shirt = w.shirt}, who);
            who += 16;
        }
        bodies_.end(groups);
        picture.waters.push_back({{kPoolWest, kWater, kPoolBack}, {0, 0, kPoolFront - kPoolBack}, {kPoolEast - kPoolWest, 0, 0}, 1});
        picture.seconds = (static_cast<double>(steps_) - 1 + share) * static_cast<double>(kStep);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        const auto add = [&](Place at) { all = mix(mix(mix(all, at.x), at.y), at.z); };
        for (const Moving& m : moving_) {
            add(world_.where(m.id).at);
        }
        for (const Walk& w : people_) {
            add(w.walker.feet());
            all = mix(all, w.walker.height());
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < kPeople; ++i) {
            const Walk& w = people_[i];
            if (w.walker.feet().y < -kPoolDeep - 0.05) {
                return std::format("walker {} is in the ground", i);
            }
            if (steps_ == kRound && !(w.crouched && w.climbed && w.swam && w.rounds > 0)) {
                const Place at = w.walker.feet();
                return std::format("walker {} has not been round: crouched {}, climbed {}, swam {}; it is at {:.1f}, {:.1f}, {:.1f}", i, w.crouched, w.climbed, w.swam, at.x, at.y, at.z);
            }
        }
        return {};
    }

private:
    static constexpr float kLiftFast = 1.3F, kLiftStrong = 30'000;
    static constexpr int kLiftWaits = 330, kRound = 3600;  // steps: from one way of the lift to the other, and until all have been round
    static constexpr rigid::Ladder kLadder{.foot = {kTowerWest, 0, kBack}, .height = kTowerHigh, .width = 0.7F, .out = {-1, 0, 0}};
    static constexpr rigid::PoolSetup kPool{.low = {kPoolWest, -kPoolDeep, kPoolBack}, .high = {kPoolEast, kWater, kPoolFront}};
    struct Moving {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };
    struct Walk {
        rigid::Walker walker;
        Colour shirt;
        float aside = 0;       // metres: so that they do not all go in one line
        std::size_t next = 0;  // of kCourse
        int waited = 0, rounds = 0;
        Place before{};
        float gone = 0, gone_before = 0, fast = 0, height = 1.8F, height_before = 1.8F;
        Vec3 ahead{1, 0, 0}, ahead_before{1, 0, 0};
        bool crouched = false, climbed = false, swam = false;
    };

    BodyId add(const rigid::Setup& setup, Colour colour) {
        moving_.push_back({world_.add(setup), setup.solid, colour, setup.where});
        return moving_.back().id;
    }

    rigid::WalkerWish along_course(Walk& w) const {
        const Way& way = kCourse[w.next];
        const bool climbs = w.next == 2;  // all have the same ladder
        const Place at = w.walker.feet();
        const Vec3 left = Place{} + way.to + Vec3{0, 0, climbs ? 0 : w.aside} - at, flat{left.x, 0, left.z};
        const float far = length(flat);
        rigid::WalkerWish wish{.velocity = far < 0.12F ? Vec3{} : flat * (std::min(kPace, far * 5) / far), .crouch = way.low || (w.next == 2 && at.x < -4.3)};
        if (climbs && w.walker.climbs()) {
            wish.velocity = {kPace, 0, static_cast<float>(kBack - at.z)};
        }
        if (far < 0.2F && std::abs(left.y) < (way.waits == Way::for_lift_down ? 9 : 0.5F) && may_go_on(w, way.waits)) {
            w.rounds += w.next + 1 == kCourse.size() ? 1 : 0;
            w.next = (w.next + 1) % kCourse.size(), w.waited = 0;
        }
        return wish;
    }
    bool may_go_on(Walk& w, Way::Waits waits) const {
        const double lift = world_.where(lift_).at.y + static_cast<double>(kLiftHigh);
        switch (waits) {
            case Way::no: return true;
            case Way::for_lift_up: return lift > kTowerHigh - 0.05 && steps_ % (2 * kLiftWaits) < kLiftWaits - 80;  // time enough to step on it
            case Way::for_lift_down: return lift < 0.3;
            case Way::turning: return ++w.waited > 260;
        }
        return true;
    }

    // The ladder, and what guides the lift.
    void draw_ironwork(Picture& picture, std::uint64_t& who) {
        constexpr Colour kIron{70, 76, 84}, kYellow{214, 172, 48};
        const auto bar = [&](Vec3 low, Vec3 high, Colour colour) { bodies_.draw(picture, {.half = (high - low) * 0.5F}, {Place{} + (low + high) * 0.5F, {}}, colour, false, who++); };
        for (const float z : {kBack - 0.3F, kBack + 0.26F}) {
            bar({kTowerWest - 0.09F, 0, z}, {kTowerWest - 0.05F, kTowerHigh + 0.0F, z + 0.04F}, kIron);
        }
        for (int i = 1; i <= 13; ++i) {
            const float y = static_cast<float>(i) * 0.3F;
            bar({kTowerWest - 0.085F, y - 0.015F, kBack - 0.26F}, {kTowerWest - 0.055F, y + 0.015F, kBack + 0.26F}, kIron);
        }
        for (const float z : {kBack - 1.16F, kBack + 1.04F}) {
            bar({kLiftX - 0.06F, 0, z}, {kLiftX + 0.06F, kTowerHigh + 2.3F, z + 0.12F}, kYellow);
        }
        bar({kLiftX - 0.06F, kTowerHigh + 2.3F, kBack - 1.16F}, {kLiftX + 0.06F, kTowerHigh + 2.44F, kBack + 1.16F}, kYellow);
    }

    Painter& painter_;
    Jobs& jobs_;
    Bodies bodies_;
    rigid::World world_;
    TextureHandle textures_{}, reliefs_{};
    std::array<ShapeHandle, kKinds> shapes_{};
    std::array<ShapeThing, kKinds> things_;
    std::vector<Moving> moving_;
    BodyId lift_;
    rigid::JointId lift_drive_;
    std::vector<Walk> people_;
    std::optional<rigid::WalkerWish> by_hand_;  // for the next step
    Vec3 looks_{1, 0, 0};                       // where the eye behind the red one looks
    int steps_ = 0;
};

const SceneEntry kEntry{"Climb and swim", "No cells, and all that legs can do: under the low roof, up the ladder, down with the lift, round on the turntable, and through the pool and out over its rim. C puts you in the red one's place: W A S D, Space to jump and to swim up, Ctrl to crouch and to dive.",
                        [](Host& host) { return std::make_unique<ClimbAndSwim>(host); }};

}  // namespace

}  // namespace lab
