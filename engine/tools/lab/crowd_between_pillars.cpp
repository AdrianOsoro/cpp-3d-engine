// Many walkers at once in a yard with a wall. All of them step on all threads, and the result is the same on any number of them.
#include "engine/creatures/creatures.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/figures.hpp"

namespace lab {

using namespace engine;

namespace {

class CrowdBetweenPillars final : public Scene {
public:
    explicit CrowdBetweenPillars(Host& host) : yard_(host), figure_(host.painter(), yard_.looks(), Yard::yellow, standing_figure()), crowd_(things_, host.jobs(), {.farthest = 1e9}) {
        yard_.fill({-kHalf, -1, -kHalf}, {kHalf, -1, kHalf}, Yard::stone);
        for (const int edge : {-kHalf, kHalf}) {
            yard_.fill({edge, 0, -kHalf}, {edge, 0, kHalf}, Yard::dark);
            yard_.fill({-kHalf, 0, edge}, {kHalf, 0, edge}, Yard::dark);
        }
        for (int z = -12; z <= 12; z += 6) {
            for (int x = -12; x <= 12; x += 6) {
                yard_.fill({x, 0, z}, {x, 3, z}, Yard::red);
            }
        }
        yard_.finish();
        nobody_.at = spot_of({0, 1000, 0});
        for (int i = 0; i < kMany; ++i) {
            crowd_.make({-14.5 + 1.5 * (i % 20), 0, -9.5 + 1.7 * (i / 20)}, static_cast<float>(i), static_cast<std::uint32_t>(i) + 1);
        }
    }

    View view() const override { return {{17, 15, 22}, {0, 0, 1}}; }

    void step() override { crowd_.step(yard_.cells(), yard_.solids(), nobody_); }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        figure_.add<Head>(things_, picture.camera, static_cast<float>(share), 200, picture.items);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        things_.each<const Walker>([&](const Walker& walker) { all = mix(mix(mix(all, walker.body.at[0]), walker.body.at[1]), walker.body.at[2]); });
        return all;
    }

private:
    static constexpr int kHalf = 17, kMany = 240;
    Yard yard_;
    Figures figure_;
    mutable Things things_;  // looking at them counts as a use
    Creatures crowd_;
    Body nobody_;  // the player that this crowd does not have
};

const SceneEntry kEntry{"Crowd between pillars", "Nobody walks through a pillar or through anybody else, and nobody gets stuck for good.",
                        [](Host& host) { return std::make_unique<CrowdBetweenPillars>(host); }};

}  // namespace

}  // namespace lab
