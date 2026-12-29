// Someone walks a course with everything that legs have to manage. They get wishes such as "forward", as from a player's keys, and
// nothing else.
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <vector>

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
    explicit WalkerOnACourse(Host& host) : yard_(host), figure_(host.painter(), yard_.looks(), Yard::red, standing_figure()), player_(kStart) {
        yard_.fill({-12, -1, -4}, {12, -1, 11}, Yard::stone);
        // Slabs, then stairs, then a level way, then down again.
        yard_.fill({-6, 0, -1}, {-5, 0, 1}, Yard::slab);
        yard_.fill({-4, 0, -1}, {-3, 0, 1}, Yard::dark);
        for (int i = 0; i < 3; ++i) {
            yard_.fill({-2 + i, 0, -1}, {-2 + i, i, 1}, Yard::dark);
            yard_.fill({-2 + i, 1 + i, -1}, {-2 + i, 1 + i, 1}, Yard::stairs);
        }
        yard_.fill({1, 0, -1}, {5, 3, 1}, Yard::dark);
        // A wall with a ladder, on the way back.
        yard_.fill({7, 0, 5}, {9, 5, 7}, Yard::dark);
        yard_.fill({6, 0, 6}, {6, 5, 6}, Yard::ladder);
        yard_.finish();
        before_ = player_.walker();
    }

    View view() const override { return {{-7.5, 17.5, 23}, {-0.2, 0, 5}}; }

    void step() override {
        before_ = player_.walker();
        ++on_the_way_;
        const Place feet = place_of(player_.walker().body.at);
        const Place& goal = kCourse[next_];
        const double x = goal.x - feet.x, z = goal.z - feet.z;
        if (std::hypot(x, z) < 0.25) {
            next_ = (next_ + 1) % kCourse.size();
            ++reached_;
            on_the_way_ = 0;
        }
        const float turn = std::remainder(static_cast<float>(std::atan2(x, -z)) - player_.walker().yaw, 2 * std::numbers::pi_v<float>);
        Wishes wishes{.forward = std::abs(turn) < 0.5F ? 1.0F : 0.0F};
        player_.turn({.turn_right = std::clamp(turn, -0.12F, 0.12F)});
        player_.step(Land{yard_}, wishes);
        if (++steps_ % kWayEvery == 0) {
            way_.push_back(place_of(player_.walker().body.at));
            if (way_.size() > kWayKept) {
                way_.erase(way_.begin());
            }
        }
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        const auto pose = [](const Walker& walker) { return Pose{.at = place_of(walker.body.at), .turn = walker.yaw}; };
        const Pose at = between(pose(before_), pose(player_.walker()), static_cast<float>(share));
        figure_.add(at, picture.camera, 200, picture.items, &picture.casters.moving, 1);
        for (std::size_t i = 0; i < kCourse.size(); ++i) {
            picture.lines.cross(kCourse[i], 0.3, i == next_ ? Colour{255, 220, 0} : Colour{255, 255, 255}, true);
        }
        for (std::size_t i = 1; i < way_.size(); ++i) {  // also seen through walls, or the walker would be lost behind the tower
            picture.lines.line(way_[i - 1], way_[i], {255, 90, 60}, true);
        }
    }

    std::uint64_t state() const override {
        const Body& body = player_.walker().body;
        return mix(mix(mix(mix(kNothingYet, body.at[0]), body.at[1]), body.at[2]), reached_);
    }

    std::string wrong() const override {
        Ground ground(yard_.cells(), yard_.solids());
        return !is_free(ground, player_.walker().body.box()) ? "the walker is in something solid" : on_the_way_ > kPatience ? std::format("the walker does not get to place {}", next_) : "";
    }

private:
    static constexpr int kPatience = 600;  // steps from one place to the next
    static constexpr Place kStart{-10.5, 0, 0.5};
    // It never leads behind the block or the tower, as seen from where the eye begins.
    static constexpr std::array kCourse{Place{4.5, 4, 0.5}, Place{7.5, 0, 0.5}, Place{7.2, 0, 3.2}, Place{4.5, 0, 3.5}, Place{4.5, 0, 6.5}, Place{8.5, 6, 6.5}, Place{8.5, 0, 10}, Place{-9.5, 0, 9.5}, kStart};
    Yard yard_;
    Figures figure_;
    Player player_;
    Walker before_;
    std::size_t next_ = 0;
    std::vector<Place> way_;  // where it came from
    static constexpr int kWayEvery = 6;
    static constexpr std::size_t kWayKept = 60;  // six seconds
    int steps_ = 0, reached_ = 0, on_the_way_ = 0;
};

const SceneEntry kEntry{"Walker on a course", "It goes up slabs and stairs without a jerk, drops down, climbs the ladder, and comes round again. The yellow cross is where it wants to go, the red line where it came from.",
                        [](Host& host) { return std::make_unique<WalkerOnACourse>(host); }};

}  // namespace

}  // namespace lab
