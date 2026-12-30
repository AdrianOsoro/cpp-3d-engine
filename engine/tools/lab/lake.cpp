// A lake that is no cells but one plain surface over a basin of steps, so the water of any game looks like this. A raft goes round on it.
#include <array>
#include <cmath>
#include <numbers>

#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/water.hpp"

namespace lab {

using namespace engine;

namespace {

class Lake final : public Scene {
public:
    explicit Lake(Host& host) : painter_(host.painter()), yard_(host), raft_(painter_, yard_, {150, 40, 150}, Yard::yellow), mast_(painter_, yard_, {12, 150, 12}, Yard::red) {
        yard_.fill({-22, -10, -22}, {21, -1, 21}, Yard::stone);
        // Each step is three metres wide and one metre deeper than the one before, down to seven.
        for (int step = 0; step < 7; ++step) {
            const int edge = 19 - 3 * step;
            yard_.fill({-edge, -1 - step, -edge}, {edge - 1, -1 - step, edge - 1}, Yard::air);
        }
        // A wall that throws a shadow on deep and shallow water, and pillars that stand in both.
        yard_.fill({-22, 0, -4}, {-3, 0, -3}, Yard::dark);
        yard_.fill({-20, 0, -4}, {-6, 7, -4}, Yard::blue);
        for (int x = -16; x <= 14; x += 6) {
            yard_.fill({x, -7, 8}, {x, 2, 8}, Yard::red);
        }
        yard_.finish();
        painter_.use_waters(std::array{Water{.red = 0.006F, .green = 0.04F, .blue = 0.045F, .sees = 6, .rough = 0.1F, .wind_east = 2, .wind_south = 1}});
    }
    ~Lake() override { painter_.use_waters({}); }
    Lake(const Lake&) = delete;
    Lake& operator=(const Lake&) = delete;

    View view() const override { return {{-1, 17, -24}, {-4, -1, 0}}; }

    void step() override { ++steps_; }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        const double now = (static_cast<double>(steps_) - 1 + share) / 60;
        const Place raft = raft_at(now);
        raft_.draw(picture, raft, 1);
        mast_.draw(picture, {raft.x, raft.y + 0.4, raft.z}, 2);
        picture.waters.push_back({{-19, kSurface, -19}, {0, 0, 38}, {38, 0, 0}, 1});
        picture.seconds = now;  // this lake's own age, so it looks the same whenever the scene is opened anew
    }

    std::uint64_t state() const override {
        const Place raft = raft_at(static_cast<double>(steps_) / 60);
        return mix(mix(mix(kNothingYet, steps_), raft.x), raft.z);
    }

private:
    static Place raft_at(double seconds) {
        const double round = seconds * 2 * std::numbers::pi / 90;
        return {4 + 7 * std::cos(round), kSurface - 0.2, 1 + 5 * std::sin(round)};
    }
    static constexpr double kSurface = -0.3;  // metres
    Painter& painter_;
    Yard yard_;
    Block raft_, mast_;
    std::uint64_t steps_ = 0;
};

const SceneEntry kEntry{"Lake without cells", "The deeper the water, the darker. The sun glitters on its waves, but not in the shadow of the wall.", [](Host& host) { return std::make_unique<Lake>(host); }};

}  // namespace

}  // namespace lab
