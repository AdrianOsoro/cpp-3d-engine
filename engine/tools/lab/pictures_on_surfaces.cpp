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

namespace lab {

using namespace engine;

namespace {

constexpr int kEdge = 512;       // points of a picture each way
constexpr float kMetres = 2;     // and how much of a surface it covers
constexpr int kRound = 20 * 60;  // steps for one turn of the crate in front
constexpr double kPiece = 4;     // floor and wall are laid in pieces of this length
constexpr int kFar = 20, kAcross = 5;  // so many of them
constexpr double kNear = 10;     // where they begin, south of the middle
constexpr float kWallHigh = 3, kWallThick = 0.4F;

// From 0 to 1, always the same for the same three numbers.
float chance(int x, int y, int kind) {
    std::uint32_t n = static_cast<std::uint32_t>(x) * 0x9e3779b1U ^ static_cast<std::uint32_t>(y) * 0x85ebca77U ^ static_cast<std::uint32_t>(kind) * 0xc2b2ae3dU;
    n = (n ^ n >> 15) * 0x2c1b3c6dU;
    n = (n ^ n >> 12) * 0x297a2d39U;
    return static_cast<float>((n ^ n >> 15) >> 8) / 0x1p24F;
}
// Soft spots, `cells` across the picture, which go on without a seam where it begins again.
float spots(int x, int y, int across, int down, int kind) {
    const float u = static_cast<float>(x) * static_cast<float>(across) / kEdge, v = static_cast<float>(y) * static_cast<float>(down) / kEdge;
    const int i = static_cast<int>(u), j = static_cast<int>(v);
    const auto soft = [](float t) { return t * t * (3 - 2 * t); };
    const float a = soft(u - static_cast<float>(i)), b = soft(v - static_cast<float>(j));
    const auto at = [&](int dx, int dy) { return chance((i + dx) % across, (j + dy) % down, kind); };
    return std::lerp(std::lerp(at(0, 0), at(1, 0), a), std::lerp(at(0, 1), at(1, 1), a), b);
}

using Colour = std::array<float, 3>;  // of a screen, 0 to 1
Colour times(Colour c, float by) { return {c[0] * by, c[1] * by, c[2] * by}; }

struct Point {
    Colour colour;
    float high = 0;   // metres
    float rough = 1;  // as a part of the thing's own
};
struct Look {
    Image image;
    Relief relief;
};
template <typename PointAt>
Look look(PointAt point_at) {
    Image out{kEdge, kEdge, {}};
    out.rgba.reserve(std::size_t{4} * kEdge * kEdge);
    std::vector<float> heights, rough;
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < kEdge; ++x) {
            const Point point = point_at(x, y);
            heights.push_back(point.high);
            rough.push_back(point.rough);
            for (const float c : point.colour) {
                out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0F, 1.0F) * 255)));
            }
            out.rgba.push_back(255);
        }
    }
    return {std::move(out), make_relief(kEdge, kEdge, heights, rough, kMetres)};
}
// How far a point is from the nearest edge of its field, in points.
int to_edge(int x, int y, int wide, int high) { return std::min({x % wide, wide - 1 - x % wide, y % high, high - 1 - y % high}); }
// A joint `deep` metres deep, and an edge that is round for so many points.
float raised(int from_edge, int joint, int round, float deep) {
    const float t = std::clamp(static_cast<float>(from_edge - joint + 1) / static_cast<float>(round), 0.0F, 1.0F);
    return deep * std::sqrt(1 - (1 - t) * (1 - t));
}

Look tiles() {
    constexpr int kTile = kEdge / 4;
    return look([](int x, int y) {
        const int i = x / kTile, j = y / kTile;
        if (to_edge(x, y, kTile, kTile) < 2) {
            return Point{{0.33F, 0.32F, 0.31F}, 0, 1};
        }
        const float bright = 0.94F + 0.06F * chance(i, j, 1) + 0.07F * (spots(x, y, 16, 16, 2) - 0.5F) + 0.04F * (spots(x, y, 64, 64, 3) - 0.5F);
        const float worn = spots(x, y, 8, 8, 10);  // where many feet went it is dull
        return Point{times((i + j) % 2 == 0 ? Colour{0.80F, 0.77F, 0.71F} : Colour{0.40F, 0.44F, 0.47F}, bright), raised(to_edge(x, y, kTile, kTile), 2, 3, 0.003F), 0.35F + 0.45F * worn * worn};
    });
}
Look bricks() {
    constexpr int kWide = kEdge / 8, kHigh = kEdge / 16;  // 25 by 12.5 cm
    return look([](int x, int y) {
        const int row = y / kHigh, moved = (x + (row % 2) * kWide / 2) % kEdge;
        const float grain = spots(x, y, 128, 128, 4) - 0.5F;
        if (to_edge(moved, y, kWide, kHigh) < 2) {
            return Point{times({0.66F, 0.63F, 0.58F}, 1 + 0.15F * grain), 0.0012F * grain};
        }
        const float bright = 0.75F + 0.35F * chance(moved / kWide, row, 5) + 0.2F * grain;
        const float dents = 0.0018F * spots(x, y, 64, 64, 11) + 0.0012F * grain;
        return Point{times({0.64F, 0.31F + 0.05F * chance(moved / kWide, row, 6), 0.23F}, bright), raised(to_edge(moved, y, kWide, kHigh), 2, 3, 0.007F) + dents, 0.9F};
    });
}
Look planks() {
    constexpr int kHigh = kEdge / 8;
    return look([](int x, int y) {
        const int plank = y / kHigh;
        if (y % kHigh < 2) {
            return Point{{0.20F, 0.13F, 0.07F}, 0};
        }
        const float grain = 0.6F * spots(x, y, 4, 128, 7) + 0.4F * spots(x, y, 16, 256, 8);  // long and thin, along the plank
        const int edge = std::min(y % kHigh, kHigh - 1 - y % kHigh);
        return Point{times({0.70F, 0.56F, 0.41F}, 0.72F + 0.2F * chance(plank, 0, 9) + 0.25F * grain), raised(edge, 2, 4, 0.005F) + 0.0022F * grain, 0.8F + 0.2F * grain};
    });
}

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
                                   .texture = {u * wide / kMetres, v * high / kMetres},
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
        const std::array<Look, 3> all{tiles(), bricks(), planks()};
        textures_ = painter_.keep_textures(std::array{all[0].image, all[1].image, all[2].image});
        reliefs_ = painter_.keep_reliefs(std::array{all[0].relief, all[1].relief, all[2].relief});
        floor_.shape = painter_.keep_shape(box({static_cast<float>(kPiece), 0.2F, static_cast<float>(kPiece)}));
        wall_.shape = painter_.keep_shape(box({kWallThick, kWallHigh, static_cast<float>(kPiece)}));
        crates_.shape = painter_.keep_shape(box({1, 1, 1}));
        for (int far = 0; far < kFar; ++far) {
            const double z = kNear - kPiece * (far + 0.5);
            for (int i = 0; i < kAcross; ++i) {
                put(floor_, {kPiece * (i - kAcross / 2), -0.2, z}, {.rough = 0.35F});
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
