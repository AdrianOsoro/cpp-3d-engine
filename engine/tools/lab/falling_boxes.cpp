// Upright boxes fall on steps, slabs and stairs. They do not push each other yet and never tilt: that needs rigid bodies, which are
// a later step of the plan. So each has a column of its own.
#include <format>
#include <vector>

#include "engine/physics/bodies.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"

namespace lab {

using namespace engine;

namespace {

class FallingBoxes final : public Scene {
public:
    explicit FallingBoxes(Host& host) : jobs_(host.jobs()), yard_(host), small_(host.painter(), yard_, {40, 40, 40}, Yard::yellow), tall_(host.painter(), yard_, {60, 120, 60}, Yard::blue), fast_(host.painter(), yard_, {50, 50, 50}, Yard::red) {
        yard_.fill({-12, -1, -12}, {11, -1, 11}, Yard::stone);
        for (int i = 0; i < 5; ++i) {
            yard_.fill({-12, i, -12}, {-5, i, -8 - i}, Yard::dark);  // a stair of whole blocks, up towards the north
        }
        for (int i = 0; i < 4; ++i) {
            yard_.fill({i, i, -12}, {i, i, -8}, Yard::stairs);
            yard_.fill({i + 1, 0, -12}, {4, i, -8}, Yard::stone);
        }
        yard_.fill({5, 0, 2}, {11, 0, 8}, Yard::slab);
        yard_.finish();
        for (int z = 0; z < kAcross; ++z) {
            for (int x = 0; x < kAcross; ++x) {
                const int i = z * kAcross + x;
                Body body;
                const bool tall = i % 3 == 0;
                body.half_width = grains_of(tall ? 0.3 : 0.2);
                body.height = grains_of(tall ? 1.2 : 0.4);
                body.at = spot_of({-11.3 + 1.33 * x, 5.2 + (i * 7 % 17) * 1.2, -11.3 + 1.33 * z});
                bodies_.push_back(body);
            }
        }
        Body fast;
        fast.half_width = grains_of(0.25);
        fast.height = grains_of(0.5);
        fast.at = spot_of({7.9, 400, 11.6});
        bodies_.push_back(fast);
        before_ = bodies_;
        Ground ground(yard_.cells(), yard_.solids());
        for (const Body& body : bodies_) {
            Span3 box = body.box();
            box.shift(1, sweep(ground, box, 1, -grains_of(1000)));
            lands_at_.push_back(place_of(box.low).y);
        }
    }

    View view() const override { return {{18, 20.5, 31}, {1, 1, 1.5}}; }

    void step() override {
        before_ = bodies_;
        ++steps_;
        step_bodies(jobs_, yard_.cells(), yard_.solids(), bodies_, kNature, 1.0F / 60);
    }

    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        for (std::size_t i = 0; i < bodies_.size(); ++i) {
            const Place was = place_of(before_[i].at), is = place_of(bodies_[i].at);
            const Place at{was.x + (is.x - was.x) * share, was.y + (is.y - was.y) * share, was.z + (is.z - was.z) * share};
            if (!bodies_[i].on_ground) {  // where it will land
                picture.lines.line(at, {at.x, lands_at_[i], at.z}, {150, 160, 170});
            }
            (i + 1 == bodies_.size() ? fast_ : i % 3 == 0 ? tall_ : small_).draw(picture, at, i + 1);
        }
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Body& body : bodies_) {
            all = mix(mix(mix(all, body.at[0]), body.at[1]), body.at[2]);
        }
        return all;
    }

    std::string wrong() const override {
        Ground ground(yard_.cells(), yard_.solids());
        for (std::size_t i = 0; i < bodies_.size(); ++i) {
            if (!is_free(ground, bodies_[i].box())) {
                return std::format("box {} is in something solid", i);
            }
            if (steps_ > kAllDown && !bodies_[i].on_ground) {
                return std::format("box {} is still in the air", i);
            }
        }
        return {};
    }

private:
    static constexpr int kAllDown = 420;  // steps
    static constexpr int kAcross = 17;
    static constexpr Nature kNature{.fastest = 300, .fastest_fall = 300};
    Jobs& jobs_;
    Yard yard_;
    Block small_, tall_, fast_;
    std::vector<Body> bodies_, before_;
    std::vector<double> lands_at_;
    int steps_ = 0;
};

const SceneEntry kEntry{"Falling boxes", "These boxes fall and land, but do not tilt or push each other yet: that comes with rigid bodies. Every one ends flat on what is under it, never in it. After six seconds a red one arrives at 126 m a second, and stops on the ground just the same.",
                        [](Host& host) { return std::make_unique<FallingBoxes>(host); }};

}  // namespace

}  // namespace lab
