// Pictures on what stands about: tiles, bricks and planks, all worked out here. The floor and the wall run far away, because that is where
// pictures on surfaces go wrong: they flicker, or turn to mud.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/view/coverings.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr int kRound = 20 * 60;  // steps for one turn of the crate in front
constexpr double kPiece = 4;     // floor and wall are laid in pieces of this length
constexpr int kFar = 20, kAcross = 5;  // so many of them
constexpr double kNear = 10;     // where they begin, south of the middle
constexpr float kWallHigh = 3, kWallThick = 0.4F;

// Stands on its underside, in the middle. Pictures lie upright on its walls, and in their true size.
Shape box(Vec3 size) {
    Shape out;
    const std::array<Vec3, 6> sides{{{0, 0, 1}, {1, 0, 0}, {0, 0, -1}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}}};
    for (const Vec3 normal : sides) {
        const Vec3 right = normal.y != 0 ? Vec3{1, 0, 0} : cross({0, 1, 0}, normal), down = cross(normal, right) * -1;
        const auto length = [&](Vec3 way) { return std::abs(way.x) * size.x + std::abs(way.y) * size.y + std::abs(way.z) * size.z; };
        const float wide = length(right), high = length(down);
        const Vec3 middle = Vec3{0, size.y / 2, 0} + normal * (length(normal) / 2);
        const auto first = static_cast<std::uint32_t>(out.corners.size());
        for (const auto& [u, v] : {std::pair{0.0F, 0.0F}, {0.0F, 1.0F}, {1.0F, 1.0F}, {1.0F, 0.0F}}) {
            out.corners.push_back({.at = middle + right * ((u - 0.5F) * wide) + down * ((v - 0.5F) * high),
                                   .normal = normal,
                                   .texture = {u * wide / kCoveringMetres, v * high / kCoveringMetres},
                                   .along = {right.x, right.y, right.z, -1}});
        }
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            out.triangles.push_back(first + corner);
        }
    }
    return out;
}

class PicturesOnSurfaces final : public Scene {
public:
    explicit PicturesOnSurfaces(Host& host) : painter_(host.painter()) {
        const std::array<Covering, 3> all{make_tiles(), make_bricks(), make_planks()};
        textures_ = painter_.keep_textures(std::array{all[0].image, all[1].image, all[2].image});
        reliefs_ = painter_.keep_reliefs(std::array{all[0].relief, all[1].relief, all[2].relief});
        floor_.shape = painter_.keep_shape(box({static_cast<float>(kPiece), 0.2F, static_cast<float>(kPiece)}));
        wall_.shape = painter_.keep_shape(box({kWallThick, kWallHigh, static_cast<float>(kPiece)}));
        crates_.shape = painter_.keep_shape(box({1, 1, 1}));
        for (int far = 0; far < kFar; ++far) {
            const double z = kNear - kPiece * (far + 0.5);
            for (int i = 0; i < kAcross; ++i) {
                const int from_middle = i - kAcross / 2;
                put(floor_, {kPiece * from_middle, -0.2, z}, {.rough = 0.35F});
            }
            put(wall_, {-kPiece * kAcross / 2 + 1, 0, z}, {.rough = 0.9F});
        }
        put(crates_, {0.6, 0, 3.4}, {.rough = 0.7F});  // the one that turns
        // The others are turned a little, and older or newer: the colour of a thing is multiplied by its picture.
        put(crates_, {-2.7, 0, 0.5}, {.red = 0.72F, .green = 0.70F, .blue = 0.68F, .rough = 0.8F}, 1.65F);
        put(crates_, {-1.4, 0, 0.2}, {.rough = 0.7F}, -0.12F);
        put(crates_, {-2.1, 1, 0.4}, {.red = 0.9F, .green = 0.82F, .blue = 0.72F, .rough = 0.7F}, 3.4F);
        put(crates_, {3.2, 0, -2}, {.red = 0.75F, .green = 0.16F, .blue = 0.09F, .rough = 0.5F}, 0.5F);  // painted red
    }
    ~PicturesOnSurfaces() override {
        painter_.place_shapes({});
        for (const Kind* const kind : {&floor_, &wall_, &crates_}) {
            painter_.forget_shape(kind->shape);
        }
        painter_.forget_textures(textures_);
        painter_.forget_textures(reliefs_);
    }

    View view() const override { return {{4.2, 2.7, 7.2}, {-0.4, 0.3, 0}}; }
    void step() override { turned_ = (turned_ + 1) % kRound; }
    void draw(Picture& picture, double share) override {
        const float angle = 2 * std::numbers::pi_v<float> * (static_cast<float>(turned_) + static_cast<float>(share)) / kRound;
        std::uint32_t layer = 0;
        for (Kind* const kind : {&floor_, &wall_, &crates_}) {
            for (std::size_t i = 0; i < kind->where.size(); ++i) {
                const bool turns = kind == &crates_ && i == 0;
                kind->things[i].at = placement({kind->where[i], turn_about({0, 1, 0}, turns ? angle : kind->turned[i])}, picture.camera.eye);
            }
            groups_[layer] = {.shape = kind->shape, .things = kind->things, .textures = textures_, .layer = layer, .who = {}, .reliefs = reliefs_};
            ++layer;
        }
        painter_.place_shapes(groups_);
    }
    std::uint64_t state() const override { return mix(kNothingYet, turned_); }

private:
    struct Kind {
        ShapeHandle shape{};
        std::vector<Place> where;
        std::vector<float> turned;  // round the upright
        std::vector<ShapeThing> things;
    };
    static void put(Kind& kind, Place at, const Surface& surface, float turned = 0) {
        kind.where.push_back(at);
        kind.turned.push_back(turned);
        kind.things.push_back({.at = {}, .surface = surface});
    }
    Painter& painter_;
    TextureHandle textures_{}, reliefs_{};
    Kind floor_, wall_, crates_;
    std::array<ShapeGroup, 3> groups_;
    int turned_ = 0;
};

const SceneEntry kEntry{"Pictures on surfaces", "Tiles, bricks and planks. Walk along the wall: far away they must neither flicker nor turn to mud, and they get no darker.",
                        [](Host& host) { return std::make_unique<PicturesOnSurfaces>(host); }};

}  // namespace

}  // namespace lab
