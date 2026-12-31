// A watchtower of beams and boards. A cutter eats a notch out of the two legs on one side, and the tower falls that way, over a fence, and breaks. There
// are no cells, and nothing is played back: which joint tears, and when, comes from the forces.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "engine/rigid/breaking/breakable.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/noises.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/timber_looks.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/coverings.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;
using rigid::BreakPlan;

namespace {

constexpr float kStep = 1.0F / 60;
constexpr float kOut = 1.1F;               // from the middle of the tower to that of a leg
constexpr float kDeck = 4.85F;             // metres above the ground, where the boards of the platform lie
constexpr rigid::Strength kNails{8e5F, 1e7F, 8e5F};      // two long nails where a board crosses a rafter, as spread over the face that they share
constexpr rigid::Strength kJoint{1.5e6F, 1.5e7F, 1.5e6F};  // a tenon in its hole, pegged
constexpr rigid::Strength kPlank{2.5e7F, 2.5e7F, 5e6F};  // sound wood along its grain; its knots make it weaker than the best

void add_board(BreakPlan& plan, Vec3 from, Vec3 to, float wide, float high, int pieces) { rigid::add_beam(plan, from, to, {0, 1, 0}, wide, high, pieces, kPlank); }

// Boards on three sides and beside the door, which looks to the south.
void add_hut(BreakPlan& plan) {
    constexpr float kFloor = kDeck + 0.04F, kWall = 1.0F, kHigh = 1.8F, kPost = 0.1F, kThick = 0.024F;
    for (const float x : {-kWall, kWall}) {
        for (const float z : {-kWall, kWall}) {
            rigid::add_beam(plan, {x, kFloor, z}, {x, kFloor + kHigh, z}, {0, 0, 1}, kPost, kPost, 4, kPlank);
        }
    }
    const float outside = kWall + kPost / 2 + kThick / 2, end = kWall + kPost / 2;
    for (int row = 0; row < 9; ++row) {
        const float y = kFloor + 0.1F + 0.2F * static_cast<float>(row);
        add_board(plan, {-end, y, -outside}, {end, y, -outside}, kThick, 0.19F, 4);
        for (const float x : {-outside, outside}) {
            if (row < 4 || row > 6) {  // a window on each side
                add_board(plan, {x, y, -end}, {x, y, end}, kThick, 0.19F, 4);
            }
        }
    }
    for (int row = 0; row < 4; ++row) {  // a low rail beside the door
        add_board(plan, {-end, kFloor + 0.1F + 0.2F * static_cast<float>(row), outside}, {-0.1F, kFloor + 0.1F + 0.2F * static_cast<float>(row), outside}, kThick, 0.19F, 2);
    }
    rigid::add_beam(plan, {-0.15F, kFloor, kWall}, {-0.15F, kFloor + 0.8F, kWall}, {0, 0, 1}, kPost, kPost, 2, kPlank);
    // The roof leans to the back.
    for (const float z : {-kWall, kWall}) {
        rigid::add_beam(plan, {-1.3F, kFloor + kHigh + 0.05F, z}, {1.3F, kFloor + kHigh + 0.05F, z}, {0, 1, 0}, kPost, kPost, 6, kPlank);
    }
    const Vec3 high{0, kFloor + kHigh + 0.55F, 1.45F}, low{0, kFloor + kHigh + 0.1F, -1.45F}, way = unit(low - high), up{0, -way.z, way.y};
    for (const float x : {-kWall, 0.0F, kWall}) {
        const auto rafter = rigid::add_beam(plan, high + Vec3{x, 0, 0}, low + Vec3{x, 0, 0}, up, 0.07F, 0.1F, 6, kPlank);
        for (const auto& [piece, z] : {std::pair{std::size_t{0}, kWall}, {std::size_t{5}, -kWall}}) {  // a short post, or a block, on the beam below
            const float under = kFloor + kHigh + 0.1F, middle = std::lerp(high.y, low.y, (high.z - z) / (high.z - low.z)), tall = middle - 0.05F - under;
            const auto post = static_cast<std::uint32_t>(plan.parts.size());
            plan.parts.push_back({.solid = {.half = {0.035F, tall / 2, 0.035F}}, .at = {{x, under + tall / 2, z}, {}}});
            plan.seams.push_back(rigid::nail(post, rafter[piece], {x, under + tall, z}, {0, 1, 0}, 0.07F, kJoint));
        }
    }
    for (int row = 0; row < 14; ++row) {
        const Vec3 at = high + way * (0.1F + 0.21F * static_cast<float>(row)) + up * 0.062F;
        rigid::add_beam(plan, at - Vec3{1.4F, 0, 0}, at + Vec3{1.4F, 0, 0}, up, 0.2F, kThick, 6, kPlank);
    }
}
// Four legs with rails and slanting boards between them, and a platform on top.
void add_stand(BreakPlan& plan) {
    constexpr float kTop = 4.5F, kLeg = 0.2F, kWay = kDeck - 0.15F - kTop, kReach = 1.7F;
    std::array<std::vector<std::uint32_t>, 4> legs;  // north-west, north-east, south-west, south-east
    for (std::size_t i = 0; i < 4; ++i) {
        const float x = i % 2 == 0 ? -kOut : kOut, z = i < 2 ? -kOut : kOut;
        legs[i] = rigid::add_beam(plan, {x, 0, z}, {x, kTop, z}, {0, 0, 1}, kLeg, kLeg, 9, kPlank);
        plan.parts[legs[i][0]].held = true;
    }
    const float inside = kOut - kLeg / 2;
    for (const float y : {1.75F, 3.25F}) {
        for (const float side : {-kOut, kOut}) {
            rigid::add_beam(plan, {-inside, y, side}, {inside, y, side}, {0, 1, 0}, 0.08F, 0.16F, 4, kPlank);
            rigid::add_beam(plan, {side, y, -inside}, {side, y, inside}, {0, 1, 0}, 0.08F, 0.16F, 4, kPlank);
        }
    }
    // From the fourth piece of one leg up to the ninth of the next, nailed to the outside of both.
    const auto slant = [&](std::size_t from, std::size_t to, Vec3 out) {
        const Vec3 low = plan.parts[legs[from][3]].at.at + out * 0.12F, high = plan.parts[legs[to][8]].at.at + out * 0.12F;
        const auto board = rigid::add_beam(plan, low, high, out, 0.14F, 0.04F, 6, kPlank);
        plan.seams.push_back(rigid::nail(legs[from][3], board.front(), low - out * 0.02F, out, 0.1F, kJoint));
        plan.seams.push_back(rigid::nail(legs[to][8], board.back(), high - out * 0.02F, out, 0.1F, kJoint));
    };
    slant(0, 1, {0, 0, -1}), slant(3, 2, {0, 0, 1}), slant(2, 0, {-1, 0, 0}), slant(1, 3, {1, 0, 0});
    for (const float z : {-kOut, kOut}) {
        rigid::add_beam(plan, {-kReach, kTop + kWay / 2, z}, {kReach, kTop + kWay / 2, z}, {0, 1, 0}, kLeg, kWay, 8, kPlank);
    }
    for (int i = 0; i < 6; ++i) {
        const float x = 0.6F * static_cast<float>(i) - 1.5F;
        rigid::add_beam(plan, {x, kDeck - 0.075F, -kReach}, {x, kDeck - 0.075F, kReach}, {0, 1, 0}, 0.1F, 0.15F, 6, kPlank);
    }
    for (int i = 0; i < 17; ++i) {
        const float z = 0.2F * static_cast<float>(i) - 1.6F;
        add_board(plan, {-kReach, kDeck + 0.02F, z}, {kReach, kDeck + 0.02F, z}, 0.19F, 0.04F, 5);
    }
}

// Thin things are nailed on, thick ones have joints.
void join(BreakPlan& plan) {
    const std::size_t before = plan.seams.size();
    rigid::join_flush(plan, kJoint);
    const auto thin = [&](std::uint32_t part) { return std::min(plan.parts[part].solid.half.y, plan.parts[part].solid.half.z) < 0.025F; };
    for (std::size_t i = before; i < plan.seams.size(); ++i) {
        rigid::BreakSeam& s = plan.seams[i];
        s.strength = thin(s.seam.one) || thin(s.seam.two) ? kNails : kJoint;
    }
}
BreakPlan make_tower() {
    BreakPlan plan;
    add_stand(plan), add_hut(plan), join(plan);
    return plan;
}
BreakPlan make_fence() {
    BreakPlan plan;
    for (int i = 0; i < 5; ++i) {
        const float z = 1.8F * static_cast<float>(i) - 3.6F;
        const auto post = rigid::add_beam(plan, {0, 0, z}, {0, 1.2F, z}, {0, 0, 1}, 0.12F, 0.12F, 3, kPlank);
        plan.parts[post[0]].held = true;
    }
    for (const float y : {0.55F, 1.0F}) {
        add_board(plan, {-0.075F, y, -4}, {-0.075F, y, 4}, 0.03F, 0.14F, 12);
    }
    join(plan);
    return plan;
}

// A drum full of teeth, upright, of radius 1 and half as high as it is `half_high`.
Shape make_cutter(float half_high) {
    return bent(144, 24, [=](float round, float down) {
        const float a = round * 2 * std::numbers::pi_v<float>, b = down * std::numbers::pi_v<float>;
        const auto squarer = [](float v) { return std::copysign(std::pow(std::abs(v), 0.12F), v); };  // a ball that is nearly a cylinder
        const float tooth = 1 - 0.09F * std::pow(0.5F + 0.5F * std::cos(12 * a + 5 * down), 2.0F), wide = squarer(std::sin(b)) * tooth;
        return Vec3{wide * std::cos(a), half_high * squarer(std::cos(b)), -wide * std::sin(a)};
    });
}

class TimberTower final : public Scene {
public:
    explicit TimberTower(Host& host) : painter_(host.painter()), jobs_(host.jobs()), bodies_(host.painter()), looks_(host.painter()), noises_(host), cutter_(painter_.keep_shape(make_cutter(kCutHigh / 2 / kCutWide))) {
        const std::array<Covering, 1> floor{make_concrete()};
        textures_ = painter_.keep_textures(std::array{floor[0].image});
        reliefs_ = painter_.keep_reliefs(std::array{floor[0].relief});
        Triangles ground(1);
        ground.box(0, {-12, -0.4F, -10}, {16, 0, 10});
        floor_ = painter_.keep_shape(ground.shape(0));
        ground_ = ground.ground();
        build();
    }
    ~TimberTower() override {
        painter_.place_shapes({});
        painter_.forget_shape(floor_), painter_.forget_shape(cutter_);
        painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
    }
    TimberTower(const TimberTower&) = delete;
    TimberTower& operator=(const TimberTower&) = delete;

    View view() const override { return {{5.6, 3.3, 11.9}, {2.3, 3.25, 0}}; }

    void step() override {
        if (steps_ == kRound) {
            build();
        }
        looks_.before(*world_, *tower_, 0), looks_.before(*world_, *fence_, 1);
        for (Loose& l : loose_) {
            l.before = world_->where(l.id);
        }
        if (cutting()) {
            // Whatever the drum touches turns to dust: the saw is as thick as the drum is high.
            const Place at = cutter_at(steps_);
            if (tower_->cut(*world_, at, {0, 1, 0}, kCutWide, kCutHigh) > 0) {
                eats_ = 14;
            }
            if (eats_ > 0) {
                --eats_, looks_.sawdust({at.x, at.y, at.z}, {0.5F, 0.25F, 0.5F});
            }
        }
        ++steps_;
        world_->step(kStep, &jobs_);
        tower_->act(*world_), fence_->act(*world_);
        for (const rigid::Breakable* const wood : {tower_.get(), fence_.get()}) {
            for (const rigid::Breakable::Broke& one : wood->broke()) {  // a beam that tears cracks like a dry branch, a nail squeaks out
                noises_.knock(one.at, Matter::wood, one.cut ? 0.5F : 60, 1.5F);
            }
        }
        noises_.knocks(*world_, [this](rigid::BodyId id) { return world_->mass(id) == 0 ? Matter::soft : Matter::wood; });
        looks_.after(*world_, *tower_, 0), looks_.after(*world_, *fence_, 1);
        looks_.fly(kStep);
    }

    void draw(Picture& picture, double share) override {
        const float part = static_cast<float>(share);
        bodies_.begin(), looks_.begin();
        for (std::size_t i = 0; i < loose_.size(); ++i) {
            bodies_.draw(picture, loose_[i].solid, between(loose_[i].before, world_->where(loose_[i].id), part), loose_[i].colour, false, i + 1);
        }
        looks_.draw(*world_, *tower_, 0, picture.camera, part, 1 << 16), looks_.draw(*world_, *fence_, 1, picture.camera, part, 2 << 16);
        looks_.draw_flying(picture, part);
        std::vector<ShapeGroup> groups = looks_.groups();
        things_[0] = {placement({}, picture.camera.eye), {.red = 0.7F, .green = 0.7F, .blue = 0.68F, .rough = 0.95F}};
        groups.push_back({.shape = floor_, .things = std::span(things_).first(1), .textures = textures_, .reliefs = reliefs_});
        if (cutting()) {
            const Transform at{between({cutter_at(steps_ - 1), {}}, {cutter_at(steps_), {}}, part).at, turn_about({0, 1, 0}, static_cast<float>(steps_) * 0.9F + part * 0.9F)};
            things_[1] = {sized(placement(at, picture.camera.eye), {kCutWide, kCutWide, kCutWide}), {.red = 0.55F, .green = 0.56F, .blue = 0.6F, .rough = 0.3F, .metal = 1}};
            groups.push_back({.shape = cutter_, .things = std::span(things_).last(1), .who = std::span(&kCutter, 1)});
        }
        bodies_.end(groups);
    }

    void knobs(Knobs& knobs) override {
        knobs.heading("The wood");
        knobs.tick("show what each part bears", looks_.strains);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const rigid::Breakable* wood : {tower_.get(), fence_.get()}) {
            all = mix(all, static_cast<std::uint64_t>(wood->open_seams()));
            for (std::size_t i = 0; i < wood->parts(); ++i) {
                if (world_->alive(wood->body(i))) {
                    const Place at = world_->where(wood->body(i)).at;
                    all = mix(mix(mix(all, at.x), at.y), at.z);
                }
            }
        }
        return all;
    }

    std::string wrong() const override {
        if (steps_ < kCut && (tower_->open_seams() > 0 || tower_->clumps() != 1 || fence_->open_seams() > 0)) {
            return std::format("{} seams of the tower and {} of the fence are open before anything has touched them", tower_->open_seams(), fence_->open_seams());
        }
        if (steps_ != kLies) {
            return {};
        }
        Vec3 middle;
        for (const std::size_t part : high_up_) {
            middle = middle + (world_->where(tower_->body(part)).at - Place{}) * (1 / static_cast<float>(high_up_.size()));
        }
        if (middle.x < 1.5F || middle.y > 1) {
            return std::format("the tower should lie to the east: what was high up is at {:.1f}, {:.1f}, {:.1f} on average", middle.x, middle.y, middle.z);
        }
        if (tower_->clumps() < 10 || fence_->open_seams() < 4) {
            return std::format("the fall broke the tower into only {} pieces, and {} seams of the fence", tower_->clumps(), fence_->open_seams());
        }
        return {};
    }

private:
    static constexpr int kCut = 90, kCutLasts = 130, kLies = 560, kRound = 780;  // steps
    static constexpr float kCutWide = 0.32F;                    // the drum: its radius
    // How high it is, and so the notch. The middle of the weight is 5 m up and 1.1 m from the edge over which the tower tips: it has to lean by 12 degrees
    // before it falls on by itself. A notch of a third of a metre only let it down on its stumps, and it fell back.
    static constexpr float kCutHigh = 0.7F;
    static constexpr float kFence = 4.6F;
    static constexpr std::uint64_t kCutter = 1000;
    struct Loose {
        BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };

    bool cutting() const { return steps_ >= kCut && steps_ < kCut + kCutLasts; }
    // It comes from the south and passes both legs on the eastern side.
    static Place cutter_at(int step) { return {kOut + 0.06, 0.85, 4.2 - 7.6 * (step - kCut) / kCutLasts}; }

    void build() {
        steps_ = 0, eats_ = 0;
        tower_.reset(), fence_.reset(), loose_.clear(), looks_.clear();
        world_ = std::make_unique<rigid::World>();
        rigid::Setup s;
        s.density = 0, s.ground = ground_;
        world_->add(s);
        BreakPlan tower = make_tower();
        high_up_.clear();
        for (std::size_t i = 0; i < tower.parts.size(); ++i) {
            if (tower.parts[i].at.at.y > kDeck) {
                high_up_.push_back(i);
            }
        }
        tower_ = std::make_unique<rigid::Breakable>(*world_, std::move(tower));
        fence_ = std::make_unique<rigid::Breakable>(*world_, make_fence(), Transform{{kFence, 0, 0}, {}});
        const auto put = [&](const rigid::Solid& solid, Place at, float density, Colour colour) {
            rigid::Setup one{.solid = solid, .where = {at, turn_about({0, 1, 0}, static_cast<float>(at.x))}};
            one.density = density;
            loose_.push_back({world_->add(one), solid, colour, one.where});
        };
        put({.shape = rigid::Shape::capsule, .half = {0.2F, 0.12F, 0}}, {0.5, kDeck + 0.37, 0.3}, 400, {60, 105, 190});
        put({.half = {0.2F, 0.16F, 0.2F}}, {1.3, kDeck + 0.21, 1.45}, 300, {190, 60, 45});
        put({.shape = rigid::Shape::ball, .half = {0.16F, 0, 0}}, {-0.3, kDeck + 0.21, -0.4}, 200, {245, 195, 60});
    }

    Painter& painter_;
    Jobs& jobs_;
    Bodies bodies_;
    TimberLooks looks_;
    Noises noises_;
    ShapeHandle cutter_, floor_{};
    TextureHandle textures_{}, reliefs_{};
    std::shared_ptr<const rigid::Ground> ground_;
    std::unique_ptr<rigid::World> world_;
    std::unique_ptr<rigid::Breakable> tower_, fence_;
    std::vector<std::size_t> high_up_;  // the parts of the platform and of the hut
    std::vector<Loose> loose_;
    std::array<ShapeThing, 2> things_;
    int steps_ = 0, eats_ = 0;
};

const SceneEntry kEntry{"Timber tower", "A cutter eats a notch out of two legs, and the tower falls to that side, over the fence. Every beam and nail bears what it bears in truth, and tears when that is too much. Tab: colours show how much each part bears.",
                        [](Host& host) { return std::make_unique<TimberTower>(host); }};

}  // namespace

}  // namespace lab
