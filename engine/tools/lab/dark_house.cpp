// A house of stone with two rooms. Daylight comes in only through its door, and a lamp hangs in the back room. Door and lamp change every few
// seconds. Its light is that of nature: the lamp sends as much as its faces shine, the ball under it throws a shadow, and walls light walls. A knob shows the same
// house as a world of blocks lights it, from cell to cell.
#include <algorithm>
#include <array>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/eye.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kRadius = 0.6F;
Shape sized_ball() {  // as it stands in the thrown light
    Shape shape = ball(16);
    std::ranges::for_each(shape.corners, [](ShapeCorner& corner) { corner.at = corner.at * kRadius; });
    return shape;
}

class DarkHouse final : public Scene {
public:
    explicit DarkHouse(Host& host) : painter_(host.painter()), yard_(host), ball_(painter_.keep_shape(ball(48))) {
        yard_.fill({-16, -1, -14}, {20, -1, 14}, Yard::stone);
        yard_.fill({-9, 0, -7}, {9, 5, 7}, Yard::stone);
        yard_.fill({-8, 0, -6}, {-1, 4, 6}, Yard::air);
        yard_.fill({1, 0, -6}, {8, 4, 6}, Yard::air);
        yard_.fill({0, 0, 1}, {0, 2, 3}, Yard::air);  // from room to room
        yard_.fill({-8, 0, 5}, {-7, 0, 6}, Yard::yellow);
        yard_.fill({2, 0, 6}, {3, 1, 6}, Yard::red);
        set_door(true);
        yard_.finish();
        painter_.adapt_eye(EyeRules{});  // or whoever comes in from the sun sees too little
        for (int i = 0; i < 4; ++i) {
            balls_.push_back({.at = {}, .surface = {.red = 0.75F, .green = 0.75F, .blue = 0.75F, .rough = i % 2 == 0 ? 0.8F : 0.2F}});
        }
        light();
    }
    ~DarkHouse() override {
        painter_.adapt_eye({});
        painter_.place_shapes({});
        painter_.forget_shape(ball_);
    }

    View view() const override { return {{-7.3, 2.6, -5.2}, {1.5, 1.0, 3.2}}; }
    BouncedLight* thrown_light() override { return as_in_nature_ ? &thrown_ : nullptr; }
    void knobs(Knobs& knobs) override {
        knobs.heading("Dark house");
        if (knobs.tick("light as in nature", as_in_nature_)) {
            light();
        }
        if (as_in_nature_ && knobs.tick("walls keep light apart", heeds_walls_)) {
            thrown_.heed_walls(heeds_walls_);
        }
    }
    void step() override {
        ++steps_;
        const int phase = steps_ / kPhase % 4;
        if (const bool open = phase < 2; open != open_) {
            set_door(open);
            light();
        }
        if (const bool lit = phase == 1 || phase == 2; lit != lit_) {
            lit_ = lit;
            yard_.change({-4, 4, -2}, lit ? Yard::lamp : Yard::air);
            light();
        }
    }
    void draw(Picture& picture, double) override {
        yard_.draw(picture);
        for (std::size_t i = 0; i < balls_.size(); ++i) {
            balls_[i].at = sized(placement(Transform{kWhere[i], {}}, picture.camera.eye), {kRadius, kRadius, kRadius});
        }
        group_ = {{{.shape = ball_, .things = balls_}}};
        painter_.place_shapes(group_);
        if (as_in_nature_) {
            picture.lamps.insert(picture.lamps.end(), yard_.lamps().begin(), yard_.lamps().end());
        }
    }
    std::uint64_t state() const override { return mix(mix(mix(kNothingYet, steps_), open_ ? 1 : 0), lit_ ? 1 : 0); }

private:
    static constexpr int kPhase = 180;  // steps
    static constexpr std::array<Place, 4> kWhere{{{-3.5, 0.6, 0.5}, {-5.2, 0.6, 3.6}, {4.5, 0.6, 2.4}, {12.5, 0.6, 5.5}}};  // two behind, one in front, one outside
    static constexpr Vec3 kLamp{1.2F, 0.85F, 0.47F};
    // Anew after everything that stands elsewhere now.
    void light() {
        if (!as_in_nature_) {
            yard_.light_cells(kLamp);
            return;
        }
        thrown_.clear();
        for (std::size_t i = 0; i < balls_.size(); ++i) {
            const Surface& of = balls_[i].surface;
            thrown_.add(small_, {kWhere[i], {}}, {of.red, of.green, of.blue});
        }
        yard_.light_as_in_nature(kLamp, thrown_);
    }
    void set_door(bool open) {
        open_ = open;
        for (int y = 0; y < 3; ++y) {
            for (int z = 1; z < 4; ++z) {
                yard_.change({9, y, z}, open ? Yard::air : Yard::blue);
            }
        }
    }
    Painter& painter_;
    Yard yard_;
    ShapeHandle ball_;
    std::vector<ShapeThing> balls_;
    std::array<ShapeGroup, 1> group_;
    Shape small_ = sized_ball();
    BouncedLight thrown_{{.low = {-15.5, 0.5, -13.5}, .counts = {19, 4, 15}, .apart = 2}};
    bool as_in_nature_ = true, heeds_walls_ = true;
    bool open_ = false, lit_ = false;
    int steps_ = 0;
};

const SceneEntry kEntry{"Dark house", "Daylight comes in only through the door, and gets weaker from room to room. Every three seconds the door or the lamp changes: with both shut the back room is dark.",
                        [](Host& host) { return std::make_unique<DarkHouse>(host); }};

}  // namespace

}  // namespace lab
