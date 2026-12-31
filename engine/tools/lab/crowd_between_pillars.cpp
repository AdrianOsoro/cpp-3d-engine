// Many walkers at once in a yard with a wall. All of them step on all threads, and the result is the same on any number of them.
#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

#include "engine/creatures/creatures.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/figures.hpp"

namespace lab {

using namespace engine;

namespace {

class CrowdBetweenPillars final : public Scene {
public:
    explicit CrowdBetweenPillars(Host& host) : yard_(host), yellow_(host.painter(), yard_.looks(), Yard::yellow, standing_figure()), blue_(host.painter(), yard_.looks(), Yard::blue, standing_figure()), crowd_(things_, host.jobs(), {.farthest = 1e9}) {
        yard_.fill({-kHalf, -1, -kHalf}, {kHalf, -1, kHalf}, Yard::stone);
        for (const int edge : {-kHalf, kHalf}) {
            yard_.fill({edge, 0, -kHalf}, {edge, 1, kHalf}, Yard::dark);  // two high: over one they jump
            yard_.fill({-kHalf, 0, edge}, {kHalf, 1, edge}, Yard::dark);
        }
        for (int z = -12; z <= 12; z += 6) {
            for (int x = -12; x <= 12; x += 6) {
                yard_.fill({x, 0, z}, {x, 3, z}, Yard::red);
            }
        }
        yard_.finish();
        nobody_.at = spot_of({0, 1000, 0});
        // In rows, but not where a pillar stands.
        Ground ground(yard_.cells(), yard_.solids());
        for (int i = 0; crowd_.size() < kMany; ++i) {
            Body body;
            const int column = i % 23, row = i / 23;
            const Place feet{-15.5 + 1.4 * column, 0, -15.5 + 1.4 * row};
            body.at = spot_of(feet);
            if (is_free(ground, body.box())) {
                const Thing one = crowd_.make(feet, static_cast<float>(i), static_cast<std::uint32_t>(i) + 1);
                things_.set(one, Rest{.place = feet});
                if (feet.x < 0) {  // so that one sees how the two halves mix
                    things_.set(one, InYellow{});
                } else {
                    things_.set(one, InBlue{});
                }
            }
        }
    }

    View view() const override { return {{18, 33, 34}, {2.2, 0, 4}}; }

    void step() override {
        crowd_.step(yard_.cells(), yard_.solids(), nobody_);
        watch();
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        yellow_.add<InYellow>(things_, picture.camera, static_cast<float>(share), 200, picture.items, &picture.casters.moving);
        blue_.add<InBlue>(things_, picture.camera, static_cast<float>(share), 200, picture.items, &picture.casters.moving);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        things_.each<const Walker>([&](const Walker& walker) { all = mix(mix(mix(all, walker.body.at[0]), walker.body.at[1]), walker.body.at[2]); });
        return all;
    }

    std::string wrong() const override {
        std::vector<Span3> boxes;
        std::string found;
        Ground ground(yard_.cells(), yard_.solids());
        things_.each<const Walker, const Rest>([&](const Walker& walker, const Rest& rest) {
            const Span3 box = walker.body.box();
            if (!is_free(ground, box)) {
                found = "someone is in a pillar or a wall";
            }
            if (std::ranges::any_of(boxes, [&](const Span3& other) { return overlap(box, other); })) {
                found = "two are in the same place";
            }
            if (const Place at = place_of(walker.body.at); at.y < 0 || std::max(std::abs(at.x), std::abs(at.z)) > kHalf + 1) {
                found = std::format("someone has left the yard: {:.1f}, {:.1f}, {:.1f}", at.x, at.y, at.z);
            }
            if (rest.steps > kPatience) {
                found = std::format("someone has not come {} m further for {} s", kFurther, kPatience / 60);
            }
            boxes.push_back(box);
        });
        return boxes.size() == kMany ? found : std::format("there are only {} of {} people left", boxes.size(), kMany);
    }

private:
    struct InYellow {};
    struct InBlue {};
    struct Rest {  // how long someone has been near one place
        Place place;
        int steps = 0;
    };
    static bool overlap(const Span3& a, const Span3& b) {
        for (std::size_t i = 0; i < 3; ++i) {
            if (a.low[i] >= b.high[i] || b.low[i] >= a.high[i]) {
                return false;
            }
        }
        return true;
    }
    void watch() {
        things_.each<const Walker, Rest>([](const Walker& walker, Rest& rest) {
            const Place at = place_of(walker.body.at);
            if (std::hypot(at.x - rest.place.x, at.z - rest.place.z) > kFurther) {
                rest = {at, 0};
            }
            ++rest.steps;
        });
    }
    static constexpr double kFurther = 1;         // metres
    static constexpr int kPatience = 20 * 60;     // steps
    static constexpr int kHalf = 17;
    static constexpr std::size_t kMany = 300;
    Yard yard_;
    Figures yellow_, blue_;
    mutable Things things_;  // looking at them counts as a use
    Creatures crowd_;
    Body nobody_;  // the player that this crowd does not have
};

const SceneEntry kEntry{"Crowd between pillars", "Nobody walks through a pillar or through anybody else, and nobody stands in one place for more than 20 seconds.",
                        [](Host& host) { return std::make_unique<CrowdBetweenPillars>(host); }};

}  // namespace

}  // namespace lab
