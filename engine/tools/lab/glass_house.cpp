// A house with a front of glass, and before it panes of every kind there is: of cells, of a box model, of triangles, and a sheet of water. They stand behind
// each other, so that it shows at once if one is drawn in the wrong place, and each has a colour. The door is a pane that opens and shuts.
// The light that surfaces throw on each other is known round the house and ends in the yard beside it, along the row of white posts.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/model.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr Int3 kLow{-9, 0, -8}, kHigh{3, 5, 0};  // the house, walls and all; its front looks south
constexpr float kPost = 4.5F;                    // where the probes end

// A bottle with its middle at the height 0.5: a body, a shoulder, a neck.
Shape bottle() {
    return bent(48, 32, [](float round, float down) {
        const float high = 1 - down, body = 0.19F, neck = 0.055F, part = std::clamp((high - 0.58F) / 0.2F, 0.0F, 1.0F);
        const float wide = high < 0.03F ? body * std::sqrt(std::max(1 - (1 - high / 0.03F) * (1 - high / 0.03F), 0.0F)) : body + (neck - body) * part * part * (3 - 2 * part);
        const float turn = round * 6.2831853F, out = down == 0 ? 0 : wide;
        return Vec3{out * std::cos(turn), high, -out * std::sin(turn)};
    });
}

BoxModel amber_door() {
    return read_model("model door\ndrives open\ncolour frame #404040 rough 0.5\ncolour pane #ff9820 clear 0.35 rough 0.03\npart all\n"
                      "turn y 1 by open every 1\nbox frame 0 0 -0.04 0.08 2.5 0.04\nbox frame 1.52 0 -0.04 1.6 2.5 0.04\nbox frame 0.08 2.42 -0.04 1.52 2.5 0.04\nbox frame 0.08 0 -0.04 1.52 0.08 0.04\n"
                      "box pane 0.08 0.08 -0.01 1.52 2.42 0.01\n", "door");
}

class GlassHouse final : public Scene {
public:
    explicit GlassHouse(Host& host) : painter_(host.painter()), yard_(host), box_(painter_.keep_shape(rounded_box({0.5F, 0.5F, 0.5F}, 0.004F, 8))), ball_(painter_.keep_shape(ball(64))), bottle_(painter_.keep_shape(bottle())), door_(amber_door()), kept_door_(painter_.keep_model(door_)) {
        painter_.use_waters(std::array{Water{.red = 0.012F, .green = 0.1F, .blue = 0.12F, .sees = 5, .rough = 0.04F, .wind_east = 0.6F, .wind_south = 0.3F},
                                        Water{.red = 0.02F, .green = 0.08F, .blue = 0.1F, .sees = 30, .rough = 0.02F, .wind_east = 0.2F, .wind_south = 0.4F}});
        yard_.fill({-16, -2, -14}, {15, -1, 15}, Yard::stone);
        yard_.fill(kLow, kHigh, Yard::white);
        yard_.fill({kLow.x + 1, 0, kLow.z + 1}, {kHigh.x - 1, kHigh.y - 1, kHigh.z - 1}, Yard::air);
        yard_.fill({kLow.x + 1, 0, kHigh.z}, {kHigh.x - 1, kHigh.y - 1, kHigh.z}, Yard::glass);
        yard_.fill({kHigh.x, 1, -6}, {kHigh.x, 3, -3}, Yard::glass);  // a window to the east
        yard_.fill({-2, 0, kHigh.z}, {-1, 2, kHigh.z}, Yard::air);    // where the door hangs
        yard_.fill({-8, -1, 5}, {-2, -1, 9}, Yard::air);              // a pool
        yard_.finish();
        const auto wall = [&](Vec3 low, Vec3 high, Vec3 colour) { thrown_.add(rounded_box((high - low) * 0.5F, 0.01F, 4), {Place{} + (low + high) * 0.5F, {}}, colour); };
        constexpr Vec3 kStone{0.17F, 0.19F, 0.2F}, kWhite{0.55F, 0.55F, 0.53F};
        wall({-16, -1, -14}, {16, 0, 16}, kStone);
        wall({-9, 0, -8}, {4, 6, -7}, kWhite), wall({-9, 0, -7}, {-8, 6, 1}, kWhite), wall({3, 4, -7}, {4, 6, 1}, kWhite), wall({-8, 5, -7}, {3, 6, 1}, kWhite);
        wall({-7.9F, 0, -6.9F}, {-7.6F, 4, 0}, {0.6F, 0.07F, 0.05F});
        for (const auto& [at, size, surface] : kThings) {
            add(box_, at, size, surface);
        }
        add(bottle_, {1.6, 1, 3.2}, {1, 1, 1}, {.red = 0.02F, .green = 0.35F, .blue = 0.06F, .rough = 0.03F, .clear = 0.7F});
        add(bottle_, {2.1, 1, 2.9}, {1, 0.85F, 1}, {.red = 0.35F, .green = 0.12F, .blue = 0.01F, .rough = 0.03F, .clear = 0.65F});
        add(bottle_, {1.2, 1, 2.8}, {0.9F, 0.7F, 0.9F}, {.red = 0.9F, .green = 0.95F, .blue = 1, .rough = 0.02F, .clear = 0.97F});
        add(ball_, {-5.5, 0.9, -3}, {0.9F, 0.9F, 0.9F}, {.red = 0.8F, .green = 0.8F, .blue = 0.8F, .rough = 0.05F, .metal = 1});
        add(ball_, {1, 0.7, -4}, {0.7F, 0.7F, 0.7F}, {.red = 0.75F, .green = 0.75F, .blue = 0.72F, .rough = 0.7F});
    }
    ~GlassHouse() override {
        painter_.use_waters({}), painter_.place_shapes({}), painter_.place_models({});
        painter_.forget_model(kept_door_);
        for (const ShapeHandle shape : {box_, ball_, bottle_}) {
            painter_.forget_shape(shape);
        }
    }
    GlassHouse(const GlassHouse&) = delete;
    GlassHouse& operator=(const GlassHouse&) = delete;

    View view() const override { return {{7.4, 2.6, 12.5}, {-1.9, 1.3, 1.5}}; }
    BouncedLight* thrown_light() override { return &thrown_; }
    void step() override { ++steps_; }
    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        groups_.clear();
        for (std::size_t i = 0; i < things_.size(); ++i) {
            things_[i].at = sized(placement({where_[i].at, {}}, picture.camera.eye), where_[i].size);
            groups_.push_back({.shape = where_[i].shape, .things = {&things_[i], 1}});
        }
        painter_.place_shapes(groups_);
        constexpr float kSteps = 300;  // to and fro
        const float open = 15 - 15 * std::cos((static_cast<float>(steps_) + static_cast<float>(share)) / kSteps * 6.2831853F);  // degrees
        place_parts(door_, Transform{{-2, 0, 0.5}, {}}, {{-open}}, picture.camera.eye, parts_);
        models_[0] = {.model = kept_door_, .placements = parts_, .variants = kOnly};
        painter_.place_models(models_);
        picture.waters.push_back({{-8, -0.2, 5}, {0, 0, 5}, {7, 0, 0}, 1});       // the pool
        picture.waters.push_back({{-1.5, 2.6, 4.6}, {0, -2.6F, 0}, {1.7F, 0, 0}, 2});  // and a sheet that falls
        picture.seconds = (static_cast<double>(steps_) - 1 + share) / 60;
    }
    std::uint64_t state() const override { return mix(kNothingYet, steps_); }

private:
    struct Where {
        ShapeHandle shape;
        Place at;
        Vec3 size;
    };
    struct Thing {
        Place at;
        Vec3 size;
        Surface surface;
    };
    static constexpr Surface kIron{.red = 0.25F, .green = 0.25F, .blue = 0.27F, .rough = 0.35F, .metal = 1}, kPlaster{.red = 0.6F, .green = 0.6F, .blue = 0.58F, .rough = 0.9F};
    static constexpr std::array kThings{
        Thing{{0.2, 1.25, 2.2}, {2.2F, 2.3F, 0.02F}, {.red = 0.05F, .green = 0.2F, .blue = 0.9F, .rough = 0.02F, .clear = 0.6F}},  // a blue pane on its foot
        Thing{{0.2, 0.05, 2.2}, {2.4F, 0.1F, 0.3F}, kIron},
        Thing{{-4.9, 0.75, 7.4}, {2.4F, 1.9F, 0.02F}, {.red = 0.85F, .green = 0.1F, .blue = 0.25F, .rough = 0.02F, .clear = 0.6F}},  // a red one that stands in the pool
        Thing{{-1.6, 1.35, 4.6}, {0.1F, 2.7F, 0.12F}, kIron}, Thing{{0.3, 1.35, 4.6}, {0.1F, 2.7F, 0.12F}, kIron}, Thing{{-0.65, 2.66, 4.6}, {2, 0.12F, 0.2F}, kIron},  // the frame of the sheet
        Thing{{1.65, 0.5, 3}, {1.5F, 1, 0.9F}, kPlaster},                                                                                 // what the bottles stand on
        Thing{{-7.75, 2, -3.5}, {0.3F, 4, 6.8F}, {.red = 0.6F, .green = 0.07F, .blue = 0.05F, .rough = 0.9F}},                              // a red wall within
        Thing{{-3, 0.6, -5}, {1.2F, 1.2F, 1.2F}, {.red = 0.75F, .green = 0.5F, .blue = 0.05F, .rough = 0.6F}},
        Thing{{kPost, 0.5, 1}, {0.15F, 1, 0.15F}, kPlaster}, Thing{{kPost, 0.5, 4}, {0.15F, 1, 0.15F}, kPlaster}, Thing{{kPost, 0.5, -2}, {0.15F, 1, 0.15F}, kPlaster}};
    static constexpr std::array<std::uint16_t, 1> kOnly{};

    void add(ShapeHandle shape, Place at, Vec3 size, const Surface& surface) {
        where_.push_back({shape, at, size});
        things_.push_back({.at = {}, .surface = surface});
    }

    Painter& painter_;
    Yard yard_;
    ShapeHandle box_, ball_, bottle_;
    BoxModel door_;
    ModelHandle kept_door_;
    BouncedLight thrown_{{.low = {-11.5, 0.5, -9.5}, .counts = {17, 7, 21}, .apart = 1}};
    std::vector<Where> where_;
    std::vector<ShapeThing> things_;
    std::vector<ShapeGroup> groups_;
    std::vector<Placement> parts_ = std::vector<Placement>(1);
    std::array<ModelGroup, 1> models_;
    int steps_ = 0;
};

const SceneEntry kEntry{"Glass house", "Panes of every kind stand behind each other: cells, a door of boxes, triangles, a sheet of water. Whatever is nearer tints what is behind it, and all mirror as brightly. Beside the white posts the light from wall to wall ends.",
                        [](Host& host) { return std::make_unique<GlassHouse>(host); }};

}  // namespace

}  // namespace lab
