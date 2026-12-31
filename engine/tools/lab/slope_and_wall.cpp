// Rigid bodies against what a formula says: a slope with two frictions, balls that bounce, a long slide over the seams between blocks, and
// two fast bodies: one against a wall one block thick, two against each other.
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "engine/rigid/world/world.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"

namespace lab {

using namespace engine;

namespace {

class SlopeAndWall final : public Scene {
public:
    explicit SlopeAndWall(Host& host) : jobs_(host.jobs()), yard_(host), bodies_(host.painter()) {
        yard_.fill({-16, -1, -12}, {15, -1, 11}, Yard::stone);
        yard_.fill({9, 0, 2}, {9, 3, 6}, Yard::dark);  // the wall, one block thick
        yard_.finish();
        for (int x = -16; x < 16; ++x) {  // block by block, so that whatever slides has seams to catch on
            for (int z = -12; z < 12; ++z) {
                unsigned covered = 0;
                covered |= x > -16 ? unsigned{rigid::kWest} : 0U;
                covered |= x < 15 ? unsigned{rigid::kEast} : 0U;
                covered |= z > -12 ? unsigned{rigid::kNorth} : 0U;
                covered |= z < 11 ? unsigned{rigid::kSouth} : 0U;
                still({x + 0.5, -0.5, z + 0.5}, {0.5F, 0.5F, 0.5F}, {}, static_cast<std::uint8_t>(covered));
            }
        }
        still({9.5, 2, 4.5}, {0.5F, 2, 2.5F}, {}, 0);
        // The slope falls one metre in two, towards the east.
        const Quat tilt = turn_about({0, 0, 1}, -kSlope);
        slope_ = {{-10, 2.6, -8}, tilt};
        still(slope_.at, {5, 0.1F, 2.5F}, tilt, 0);
        shown_.push_back({{}, {.half = {5, 0.1F, 2.5F}}, {190, 190, 190}, slope_});
        slides_ = on_slope(-1.2F, 0.3F, {255, 170, 70});
        stays_ = on_slope(1.2F, 0.7F, {140, 230, 140});
        for (int i = 0; i < 4; ++i) {
            rigid::Setup ball{.solid = {.shape = rigid::Shape::ball, .half = {0.4F, 0, 0}}, .where = {{-1.0 + 1.6 * i, 4.4, -9}, {}}};
            ball.bounce = static_cast<float>(i) * 0.3F;
            balls_.push_back(show(ball, {255, static_cast<std::uint8_t>(110 + 40 * i), static_cast<std::uint8_t>(90 + 50 * i)}));
        }
        rigid::Setup slide{.solid = {.half = {0.4F, 0.4F, 0.4F}}, .where = {{-15, 0.4, -4.5}, {}}, .velocity = {9, 0, 0}};
        slide.friction = 0.6F * 0.25F * 0.25F;  // with the ground's 0.6 that makes 0.15
        long_ = show(slide, {130, 200, 255});
        rigid::Setup fast{.solid = {.half = {0.25F, 0.25F, 0.25F}}, .where = {{-14, 1.5, 4.5}, {}}, .velocity = {100, 0, 0}, .spin = {3, 5, 1}};
        fast_ = show(fast, {255, 90, 90});
        fast.where.at = {-14, 1.5, 9.5}, fast.velocity = {40, 2, 0};
        left_ = show(fast, {255, 230, 90});
        fast.where.at = {14, 1.5, 9.5}, fast.velocity = {-40, 2, 0};
        right_ = show(fast, {200, 130, 255});
    }

    View view() const override { return {{0, 15, 23}, {0, 0, -1.5}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = s.id == rigid::BodyId{} ? s.before : world_.where(s.id);
        }
        world_.step(1.0F / 60, &jobs_);
        ++steps_;
        // Later it may well roll round the end of the wall. But it is never inside, and never behind it right after the blow.
        const Place red = world_.where(fast_).at;
        const bool beside = red.z < 2 || red.z > 7 || red.y > 4;
        in_wall_ = in_wall_ || (!beside && red.x > 9 && (red.x < 10 || steps_ < 60));
        hop_ = std::max(hop_, world_.where(long_).at.y - 0.4);
        passed_ = passed_ || (steps_ < 30 && world_.where(left_).at.x > world_.where(right_).at.x);
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        bodies_.begin();
        std::uint64_t who = 0;  // no body ever leaves the list, so its place there is as good as a name
        for (const Shown& s : shown_) {
            const bool still = s.id == rigid::BodyId{};
            bodies_.draw(picture, s.solid, still ? s.before : between(s.before, world_.where(s.id), static_cast<float>(share)), s.colour, !still && world_.asleep(s.id), ++who);
        }
        bodies_.end();
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Shown& s : shown_) {
            if (s.id != rigid::BodyId{}) {
                const Transform& t = world_.where(s.id);
                all = mix(mix(mix(all, t.at.x), t.at.y), t.at.z);
                all = mix(mix(mix(mix(all, t.turn.x), t.turn.y), t.turn.z), t.turn.w);
            }
        }
        return all;
    }

    std::string wrong() const override {
        if (in_wall_) {
            return "the red box got into the wall";
        }
        if (passed_) {
            return "the yellow and the violet box flew through each other";
        }
        if (hop_ > 0.01) {
            return std::format("the blue box hopped {:.3f} m", hop_);
        }
        const auto gone = [&](rigid::BodyId id) {
            const Vec3 way = world_.where(id).at - starts_[id == slides_ ? 0 : 1];
            return std::sqrt(dot(way, way));
        };
        if (steps_ == 60) {  // one second on the slope: half of g (sin - friction cos)
            const float wanted = 0.5F * 9.81F * (std::sin(kSlope) - 0.3F * std::cos(kSlope));
            if (std::abs(gone(slides_) - wanted) > 0.06F || gone(stays_) > 0.03F) {
                return std::format("after a second on the slope the orange box went {:.3f} m, not {:.3f}, and the green one {:.3f}", gone(slides_), wanted, gone(stays_));
            }
        }
        if (steps_ == 480) {  // v squared / (2 g friction)
            const double went = world_.where(long_).at.x + 15, wanted = 81 / (2 * 9.81 * 0.15);
            if (std::abs(went - wanted) > 0.3 || !world_.asleep(long_)) {
                return std::format("the blue box slid {:.2f} m, not {:.2f}", went, wanted);
            }
        }
        return {};
    }

private:
    static constexpr float kSlope = 0.46365F;  // atan(1/2)
    struct Shown {
        rigid::BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
    };

    void still(Place middle, Vec3 half, Quat turn, std::uint8_t covered) {
        rigid::Setup s{.solid = {.covered = covered, .half = half}, .where = {middle, turn}};
        s.density = 0;
        world_.add(s);
    }
    rigid::BodyId show(const rigid::Setup& setup, Colour colour) {
        const rigid::BodyId id = world_.add(setup);
        shown_.push_back({id, setup.solid, colour, setup.where});
        return id;
    }
    rigid::BodyId on_slope(float z, float friction, Colour colour) {
        rigid::Setup s{.solid = {.half = {0.4F, 0.4F, 0.4F}}, .where = slope_ * Local{{-4, 0.5F, z}, {}}};
        s.friction = friction * friction / 0.6F;  // so that with the slope's 0.6 it makes `friction`
        starts_.push_back(s.where.at);
        return show(s, colour);
    }

    Jobs& jobs_;
    Yard yard_;
    Bodies bodies_;
    rigid::World world_;
    Transform slope_;
    std::vector<Shown> shown_;
    std::vector<rigid::BodyId> balls_;
    std::vector<Place> starts_;
    rigid::BodyId slides_, stays_, long_, fast_, left_, right_;
    double hop_ = 0;
    bool passed_ = false, in_wall_ = false;
    int steps_ = 0;
};

const SceneEntry kEntry{"Slope and wall", "Slope: the slippery orange box slides, the rough green one stays. Balls: each bounces higher than the one left of it. The blue box slides over the seams of the ground without a hop. The red one hits the wall at 100 m a second and does not get in; the yellow and violet ones hit each other.",
                        [](Host& host) { return std::make_unique<SlopeAndWall>(host); }};

}  // namespace

}  // namespace lab
