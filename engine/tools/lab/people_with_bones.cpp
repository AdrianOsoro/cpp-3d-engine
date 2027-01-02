// People with bones, on a small square of stone without cells: some go up the stairs, over the terrace and down the ramp; some run round it all and jump over
// two beams; some stand on the terrace and wave when the runners come by.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/tools/lab/people.hpp"
#include "engine/tools/lab/noises.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/coverings.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr int kStairs = 8;
constexpr float kRise = 0.15F, kTread = 0.32F, kHigh = kStairs * kRise;
constexpr float kWest = -4, kEast = 4, kBack = -5, kFront = -1.2F;  // the terrace
constexpr float kFoot = kWest - kStairs * kTread, kRampEnd = kEast + 6;
constexpr float kBeamX = 5, kBeamHigh = 0.5F, kLaneFront = 3.4F, kLaneBack = -7.4F, kLaneEnd = 13;

enum Kind : std::size_t { kPaving, kStone, kBrick, kWood, kKinds };

Triangles make_square() {
    Triangles all(kKinds);
    all.box(kPaving, {-24, -0.5F, -18}, {24, 0, 14});
    all.box(kStone, {kWest, 0, kBack}, {kEast, kHigh, kFront});
    for (int i = 0; i < kStairs; ++i) {
        const float x = kFoot + static_cast<float>(i) * kTread;
        all.box(kStone, {x, 0, kBack}, {kWest, static_cast<float>(i + 1) * kRise, kFront});
    }
    all.quad(kStone, {kEast, kHigh, kBack}, {kEast, kHigh, kFront}, {kRampEnd, 0, kFront}, {kRampEnd, 0, kBack});
    all.triangle(kStone, {Vec3{kEast, 0, kFront}, Vec3{kRampEnd, 0, kFront}, Vec3{kEast, kHigh, kFront}}, {Vec3{0, 0, 1}, Vec3{0, 0, 1}, Vec3{0, 0, 1}});
    all.triangle(kStone, {Vec3{kEast, 0, kBack}, Vec3{kEast, kHigh, kBack}, Vec3{kRampEnd, 0, kBack}}, {Vec3{0, 0, -1}, Vec3{0, 0, -1}, Vec3{0, 0, -1}});
    all.box(kBrick, {kWest, kHigh, kBack}, {kEast, kHigh + 0.55F, kBack + 0.3F});  // a low wall at the back of the terrace
    for (const float x : {-kBeamX, kBeamX}) {
        all.box(kWood, {x - 0.09F, kBeamHigh - 0.16F, kLaneFront - 1}, {x + 0.09F, kBeamHigh, kLaneFront + 1});
        for (const float z : {kLaneFront - 0.85F, kLaneFront + 0.7F}) {
            all.box(kWood, {x - 0.07F, 0, z}, {x + 0.07F, kBeamHigh - 0.16F, z + 0.15F});
        }
    }
    return all;
}

struct Going {  // round a course for ever
    std::size_t next = 0;
    float aside = 0, pace = 1.2F;
    int rounds = 0;
};
constexpr std::array kOverTerrace{Vec3{kWest + 0.4F, 0, -2.7F}, Vec3{kEast, 0, -2.7F}, Vec3{kRampEnd + 0.8F, 0, -2.7F}, Vec3{kRampEnd + 1.2F, 0, 0.9F}, Vec3{kFoot - 1.2F, 0, 0.9F}, Vec3{kFoot - 0.9F, 0, -2.7F}};
constexpr std::array kRoundAll{Vec3{kLaneEnd - 2, 0, kLaneFront}, Vec3{kLaneEnd, 0, kLaneFront - 2}, Vec3{kLaneEnd, 0, kLaneBack + 2}, Vec3{kLaneEnd - 2, 0, kLaneBack}, Vec3{2 - kLaneEnd, 0, kLaneBack}, Vec3{-kLaneEnd, 0, kLaneBack + 2}, Vec3{-kLaneEnd, 0, kLaneFront - 2}, Vec3{2 - kLaneEnd, 0, kLaneFront}};

rigid::WalkerWish along(std::span<const Vec3> course, Going& going, Place at) {
    // Everybody keeps the same side of the line, so that the lanes stay apart in the bends too.
    const Vec3 goal = course[going.next], from = course[(going.next + course.size() - 1) % course.size()];
    const Vec3 way = unit(goal - from), side{-way.z, 0, way.x};
    const Vec3 to = Place{} + goal + side * going.aside - Place{at.x, 0, at.z};
    const float left = dot(to, way);
    if (left < 0.25F) {
        going.next = (going.next + 1) % course.size();
        going.rounds += going.next == 0 ? 1 : 0;
    }
    return {.velocity = unit(way + side * std::clamp(dot(to, side), -0.7F, 0.7F)) * going.pace};
}

class PeopleWithBones final : public Scene {
public:
    explicit PeopleWithBones(Host& host) : painter_(host.painter()), jobs_(host.jobs()), people_(painter_), noises_(host) {
        const std::array<Covering, kKinds> looks{make_stones(), make_cut_stone(), make_bricks(), make_timber()};
        textures_ = painter_.keep_textures(std::array{looks[0].image, looks[1].image, looks[2].image, looks[3].image});
        reliefs_ = painter_.keep_reliefs(std::array{looks[0].relief, looks[1].relief, looks[2].relief, looks[3].relief});
        const Triangles square = make_square();
        for (std::size_t kind = 0; kind < kKinds; ++kind) {
            shapes_[kind] = painter_.keep_shape(square.shape(kind));
        }
        rigid::Setup ground;
        ground.ground = square.ground(), ground.density = 0;
        world_.add(ground);
        constexpr std::array<float, kRunners> kAhead{-9, -11.4F, -7};
        for (std::size_t i = 0; i < kRunners; ++i) {  // the first is the one that one can take over
            people_.add({static_cast<double>(kAhead[i]), 0.02, static_cast<double>(kLaneFront)}, {1, 0, 0});
            goings_.push_back({.next = 0, .aside = 0.55F * (static_cast<float>(i) - 1), .pace = kRuns - 0.1F * static_cast<float>(i)});
        }
        constexpr std::array<Place, kWalkers> kFrom{{{-7.9, 0.02, -2.4}, {-5.2, 0.92, -3.1}, {-2, 1.22, -2.6}, {1.2, 1.22, -3.1}, {6.5, 0.75, -2.5}, {9.5, 0.12, -3}, {6, 0.02, 0.9}, {1.5, 0.02, 0.6}, {-3.4, 0.02, 1.1}, {-7, 0.02, 0.7}}};
        constexpr std::array<std::size_t, kWalkers> kNext{0, 0, 1, 1, 2, 2, 4, 4, 4, 4};
        for (std::size_t i = 0; i < kWalkers; ++i) {
            const float to = kNext[i] == 4 ? -1.0F : 1.0F;
            people_.add(kFrom[i], {to, 0, 0});
            goings_.push_back({.next = kNext[i], .aside = 0.5F * static_cast<float>(i % 3) - 0.5F, .pace = 1.04F + 0.04F * static_cast<float>(i * 7 % 5)});
        }
        for (std::size_t i = 0; i < kOnlookers; ++i) {
            const double x = -3.4 + 1.15 * static_cast<double>(i) + 0.2 * std::sin(static_cast<double>(i) * 2.4);
            people_.add({x, static_cast<double>(kHigh) + 0.02, static_cast<double>(kFront) - 0.4 - 0.12 * static_cast<double>(i % 3)}, {0, 0, 1});
        }
    }
    ~PeopleWithBones() override {
        painter_.place_shapes({});
        for (const ShapeHandle shape : shapes_) {
            painter_.forget_shape(shape);
        }
        painter_.forget_textures(textures_), painter_.forget_textures(reliefs_);
    }
    PeopleWithBones(const PeopleWithBones&) = delete;
    PeopleWithBones& operator=(const PeopleWithBones&) = delete;

    View view() const override { return {{-6.8, 2.9, 9.2}, {-0.6, 0.75, -1.2}}; }
    std::optional<View> seat(double) const override {
        const Place at = people_.walker(0).feet();
        return View{at + looks_ * -3.6F + Vec3{0, 2, 0}, at + looks_ * 2 + Vec3{0, 1, 0}};
    }
    void steer(const Actions& actions, bool up, bool) override {
        looks_ = turned(turn_about({0, 1, 0}, -actions.turn_right - actions.right * 0.02F), looks_);
        const Vec3 right{-looks_.z, 0, looks_.x};
        by_hand_ = rigid::WalkerWish{.velocity = (looks_ * actions.forward + right * actions.right) * kRuns, .jump = up ? 0.8F : 0};
    }

    void step() override {
        ++steps_;
        for (std::size_t i = 0; i < people_.size(); ++i) {
            const Place at = people_.walker(i).feet();
            if (i >= goings_.size()) {
                const Vec3 to = people_.walker(0).feet() - at;
                const bool comes = length(to) < 6.5F + 0.4F * static_cast<float>(i % 4) && to.z > 0;
                people_.step(i, world_, {}, comes ? to : Vec3{0, 0, 1}, comes);
                continue;
            }
            const bool runs = i < kRunners;
            rigid::WalkerWish wish = i == 0 && by_hand_ ? *by_hand_ : along(runs ? std::span<const Vec3>(kRoundAll) : std::span<const Vec3>(kOverTerrace), goings_[i], at);
            if (runs && !(i == 0 && by_hand_) && wish.velocity.x > 1) {  // the beams are higher than a step: nobody gets over them without
                for (const double beam : {-static_cast<double>(kBeamX), static_cast<double>(kBeamX)}) {
                    const double before = beam - at.x;
                    wish.jump = before > 0.95 && before < 1.15 && at.z > 1 ? 0.72F : wish.jump;
                }
            }
            people_.step(i, world_, wish, {}, false);
            if (people_.trod()) {
                noises_.step_of_a_foot(at, length(wish.velocity));
            }
            jumped_ = std::max(jumped_, runs ? static_cast<float>(at.y) : 0);
        }
        by_hand_.reset();
        world_.step(kStep, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        people_.seen_from(picture.camera.eye);
        const std::array<Surface, kKinds> surfaces{{{.red = 0.74F, .green = 0.72F, .blue = 0.68F, .rough = 0.9F}, {.red = 0.86F, .green = 0.82F, .blue = 0.75F, .rough = 0.85F}, {.red = 0.95F, .green = 0.9F, .blue = 0.85F, .rough = 0.9F}, {.red = 0.8F, .green = 0.62F, .blue = 0.42F, .rough = 0.7F}}};
        groups_.clear();
        for (std::size_t kind = 0; kind < kKinds; ++kind) {
            things_[kind] = {placement(Transform{}, picture.camera.eye), surfaces[kind]};
            groups_.push_back({.shape = shapes_[kind], .things = {&things_[kind], 1}, .textures = textures_, .layer = static_cast<std::uint32_t>(kind), .reliefs = reliefs_});
        }
        people_.show(picture, static_cast<float>(share), groups_, 1);
        painter_.place_shapes(groups_);
    }

    std::uint64_t state() const override { return people_.state(kNothingYet); }

    std::string wrong() const override {
        for (std::size_t i = 0; i < people_.size(); ++i) {
            const Place at = people_.walker(i).feet();
            if (at.y < -0.05) {
                return std::format("person {} is in the ground", i);
            }
            if (steps_ == kRound && i < goings_.size() && goings_[i].rounds == 0) {
                return std::format("person {} has not been round; they are at {:.1f}, {:.1f}, {:.1f}", i, at.x, at.y, at.z);
            }
        }
        if (steps_ == kRound && jumped_ < kBeamHigh) {
            return std::format("nobody has jumped over a beam: {:.2f} m high at most", jumped_);
        }
        if (steps_ == kRound && people_.slides() > kSlides) {
            return std::format("a foot slides at {:.2f} m/s while it stands", people_.slides());
        }
        return {};
    }

private:
    static constexpr float kStep = 1.0F / 60, kRuns = 2.1F;  // metres a second: about 180 steps a minute
    static constexpr int kRound = 2700;  // steps, until everybody has been round
    static constexpr double kSlides = 0.1;   // metres a second
    static constexpr std::size_t kRunners = 3, kWalkers = 10, kOnlookers = 7;
    Painter& painter_;
    Jobs& jobs_;
    rigid::World world_;
    People people_;
    Noises noises_;
    TextureHandle textures_{}, reliefs_{};
    std::array<ShapeHandle, kKinds> shapes_{};
    std::array<ShapeThing, kKinds> things_;
    std::vector<ShapeGroup> groups_;
    std::vector<Going> goings_;
    std::optional<rigid::WalkerWish> by_hand_;
    Vec3 looks_{1, 0, 0};
    float jumped_ = 0;
    int steps_ = 0;
};

const SceneEntry kEntry{"People with bones", "Nobody treads on air: the feet find the stairs, the ramp and the flat. Who runs jumps over the beams, and who looks on waves. C puts you in the place of one who runs: W A S D, and Space to jump.",
                        [](Host& host) { return std::make_unique<PeopleWithBones>(host); }};

}  // namespace

}  // namespace lab
