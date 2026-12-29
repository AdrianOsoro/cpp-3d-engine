// Rigid bodies: a tower of ten and a wall of crates stand still, then a heavy ball rolls into them. Bodies are seen as outlines: the
// graphics card cannot draw a turned box yet, that comes with the models of step D. Only edges that the eye could see are drawn.
#include <cmath>
#include <format>
#include <numbers>
#include <vector>

#include "engine/rigid/world.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"

namespace lab {

using namespace engine;

namespace {

class TowerAndBall final : public Scene {
public:
    explicit TowerAndBall(Host& host) : jobs_(host.jobs()), yard_(host) {
        yard_.fill({-20, -1, -20}, {19, -1, 19}, Yard::stone);
        yard_.fill({6, 0, -6}, {8, 0, -4}, Yard::dark);
        yard_.finish();
        ground({0, -0.5, 0}, {20, 0.5F, 20});
        ground({7.5, 0.5, -4.5}, {1.5F, 0.5F, 1.5F});
        for (int i = 0; i < 10; ++i) {
            crate({0, 0.5 + i, 0}, {0.5F, 0.5F, 0.5F}, {255, 205, 90});
        }
        for (int row = 0; row < 6; ++row) {  // a wall, every other row a third of a crate farther
            for (int i = 0; i < 6; ++i) {
                crate({4.5, 0.4 + row * 0.8, -3.2 + i * 1.25 + (row % 2) * 0.4}, {0.4F, 0.4F, 0.6F}, {130, 200, 255});
            }
        }
        crate({7.5, 3, -6.15}, {0.4F, 0.4F, 0.4F}, {140, 230, 140});  // lands with its middle just beside the edge and tips over
        rigid::Setup ball{.solid = {.shape = rigid::Shape::ball, .half = {1, 0, 0}}, .where = {{-14, 1, 0.1}, {}}};
        ball.density = 1500;
        ball_ = world_.add(ball);
        shown_.push_back({ball_, ball.solid, {255, 110, 90}, ball.where});
    }

    View view() const override { return {{-9, 9, 19}, {2.5, 3.2, 0}}; }

    void step() override {
        for (Shown& s : shown_) {
            s.before = world_.where(s.id);
        }
        if (++steps_ == kRolls) {
            world_.push(ball_, {world_.mass(ball_) * 22, 0, 0});
        }
        world_.step(1.0F / 60, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        for (const Shown& s : shown_) {
            const Transform at = between(s.before, world_.where(s.id), static_cast<float>(share));
            const Colour colour = world_.asleep(s.id) ? Colour{static_cast<std::uint8_t>(s.colour.red / 2), static_cast<std::uint8_t>(s.colour.green / 2), static_cast<std::uint8_t>(s.colour.blue / 2)} : s.colour;
            s.solid.shape == rigid::Shape::ball ? draw_ball(picture, at, s.solid.half.x, colour) : draw_box(picture, at, s.solid.half, colour);
        }
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Shown& s : shown_) {
            const Transform& t = world_.where(s.id);
            all = mix(mix(mix(all, t.at.x), t.at.y), t.at.z);
            all = mix(mix(mix(mix(all, t.turn.x), t.turn.y), t.turn.z), t.turn.w);
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < shown_.size(); ++i) {
            const Place at = world_.where(shown_[i].id).at;
            if (std::abs(at.x) < 20 && std::abs(at.z) < 20 && at.y < 0.2) {
                return std::format("body {} is in the ground", i);
            }
            if (steps_ > 90 && steps_ < kRolls && i < 10 && (std::abs(at.x) > 1e-3 || std::abs(at.z) > 1e-3 || !world_.asleep(shown_[i].id))) {
                return std::format("crate {} of the tower does not stand still", i);
            }
            if (steps_ == kRolls - 1 && i >= 10 && i < 46 && std::abs(at.y - shown_[i].starts) > 0.05) {
                return std::format("crate {} of the wall fell before the ball came", i);
            }
            if (steps_ == kRolls - 1 && i == 46 && at.y > 0.9) {
                return "the green crate did not tip over the edge";
            }
        }
        return {};
    }

private:
    static constexpr int kRolls = 150;
    struct Shown {
        rigid::BodyId id;
        rigid::Solid solid;
        Colour colour;
        Transform before;
        double starts = before.at.y;
    };

    void ground(Place middle, Vec3 half) {
        rigid::Setup s{.solid = {.half = half}, .where = {middle, {}}};
        s.density = 0;
        world_.add(s);
    }
    void crate(Place middle, Vec3 half, Colour colour) {
        const rigid::Setup s{.solid = {.half = half}, .where = {middle, {}}};
        shown_.push_back({world_.add(s), s.solid, colour, s.where});
    }

    static void draw_box(Picture& picture, const Transform& at, Vec3 half, Colour colour) {
        const Vec3 eye = turned(back(at.turn), picture.camera.eye - at.at);  // as the box sees it
        const auto seen = [&](int axis, float side) { return (axis == 0 ? eye.x * side - half.x : axis == 1 ? eye.y * side - half.y : eye.z * side - half.z) > 0; };
        for (int axis = 0; axis < 3; ++axis) {
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            for (const float su : {-1.0F, 1.0F}) {
                for (const float sv : {-1.0F, 1.0F}) {
                    if (seen(u, su) || seen(v, sv)) {  // an edge belongs to two faces
                        const auto corner = [&](float along) {
                            const auto side = [&](int k) { return k == axis ? along : k == u ? su : sv; };
                            return at.put({half.x * side(0), half.y * side(1), half.z * side(2)});
                        };
                        picture.lines.line(corner(-1), corner(1), colour);
                    }
                }
            }
        }
    }
    static void draw_ball(Picture& picture, const Transform& at, float radius, Colour colour) {
        constexpr int kParts = 32;
        for (int circle = 0; circle < 6; ++circle) {  // six circles through its poles, so that one sees it roll
            const Quat turn = turn_about({0, 1, 0}, static_cast<float>(circle) * std::numbers::pi_v<float> / 6);
            Place last;
            for (int i = 0; i <= kParts; ++i) {
                const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / kParts;
                const Place next = at.put(turned(turn, {radius * std::cos(angle), radius * std::sin(angle), 0}));
                if (i > 0) {
                    picture.lines.line(last, next, colour);
                }
                last = next;
            }
        }
    }

    Jobs& jobs_;
    Yard yard_;
    rigid::World world_;
    std::vector<Shown> shown_;
    rigid::BodyId ball_;
    int steps_ = 0;
};

const SceneEntry kEntry{"Tower and ball", "A tower of ten and a wall stand still and fall asleep: then they are darker. After two and a half seconds a ball of six tonnes rolls into them. Nothing may end in the ground or in another. The green crate lands beside an edge and tips over.",
                        [](Host& host) { return std::make_unique<TowerAndBall>(host); }};

}  // namespace

}  // namespace lab
