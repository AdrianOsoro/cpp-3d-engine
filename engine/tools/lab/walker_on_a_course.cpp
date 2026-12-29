// Someone walks a course with everything that legs have to manage. They get wishes such as "forward", as from a player's keys, and
// nothing else.
#include <array>
#include <cmath>
#include <numbers>

#include "engine/physics/walker.hpp"
#include "engine/things/motion.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/figures.hpp"

namespace lab {

using namespace engine;

namespace {

struct Land {
    const Yard& yard;
    const CellMap& cells() const { return yard.cells(); }
    const SolidTable& solids() const { return yard.solids(); }
};

class WalkerOnACourse final : public Scene {
public:
    explicit WalkerOnACourse(Host& host) : yard_(host), figure_(host.painter(), yard_.looks(), Yard::blue, standing_figure()), player_(kStart) {
        yard_.fill({-12, -1, -8}, {13, -1, 7}, Yard::stone);
        // Slabs, then stairs, then a level way, then down again.
        yard_.fill({-6, 0, -1}, {-5, 0, 1}, Yard::slab);
        yard_.fill({-4, 0, -1}, {-3, 0, 1}, Yard::stone);
        for (int i = 0; i < 3; ++i) {
            yard_.fill({-2 + i, 0, -1}, {-2 + i, i, 1}, Yard::stone);
            yard_.fill({-2 + i, 1 + i, -1}, {-2 + i, 1 + i, 1}, Yard::stairs);
        }
        yard_.fill({1, 0, -1}, {5, 3, 1}, Yard::stone);
        // A wall with a ladder, on the way back.
        yard_.fill({6, 0, 5}, {8, 5, 7}, Yard::dark);
        yard_.fill({5, 0, 6}, {5, 5, 6}, Yard::ladder);
        yard_.finish();
        before_ = player_.walker();
    }

    View view() const override { return {{-3, 9, 17}, {0.5, 1.5, 0}}; }

    void step() override {
        before_ = player_.walker();
        const Place feet = place_of(player_.walker().body.at);
        const Place& goal = kCourse[next_];
        const double x = goal.x - feet.x, z = goal.z - feet.z;
        if (std::hypot(x, z) < 0.25) {
            next_ = (next_ + 1) % kCourse.size();
            ++reached_;
        }
        const float turn = std::remainder(static_cast<float>(std::atan2(x, -z)) - player_.walker().yaw, 2 * std::numbers::pi_v<float>);
        Wishes wishes{.forward = std::abs(turn) < 0.5F ? 1.0F : 0.0F};
        player_.turn({.turn_right = std::clamp(turn, -0.12F, 0.12F)});
        player_.step(Land{yard_}, wishes);
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        const auto pose = [](const Walker& walker) { return Pose{.at = place_of(walker.body.at), .turn = walker.yaw}; };
        const Pose at = between(pose(before_), pose(player_.walker()), static_cast<float>(share));
        figure_.add(at, picture.camera, 200, picture.items);
        for (std::size_t i = 0; i < kCourse.size(); ++i) {
            picture.lines.cross(kCourse[i], 0.3, i == next_ ? Colour{255, 220, 0} : Colour{150, 150, 150}, true);
        }
    }

    std::uint64_t state() const override {
        const Body& body = player_.walker().body;
        return mix(mix(mix(mix(kNothingYet, body.at[0]), body.at[1]), body.at[2]), reached_);
    }

private:
    static constexpr Place kStart{-10.5, 0, 0.5};
    static constexpr std::array kCourse{Place{4.5, 4, 0.5}, Place{9.5, 0, 0.5}, Place{9.5, 0, 3.5}, Place{3.5, 0, 3.5}, Place{3.5, 0, 6.5}, Place{7.5, 6, 6.5}, Place{10.5, 0, 6.5}, Place{10.5, 0, 3.5}, Place{-9.5, 0, 3.5}, kStart};
    Yard yard_;
    Figures figure_;
    Player player_;
    Walker before_;
    std::size_t next_ = 0;
    int reached_ = 0;
};

const SceneEntry kEntry{"Walker on a course", "It goes up slabs and stairs without a jerk, drops down, climbs the ladder, and comes round again. The yellow cross is where it wants to go.",
                        [](Host& host) { return std::make_unique<WalkerOnACourse>(host); }};

}  // namespace

}  // namespace lab
