// What a surface is made of point by point, on the graphics card: small pictures of known numbers on a sheet that fills the view, each against a sheet that is
// told the same with one number for all of it, or that has the same picture laid out by its corners. The exposure is that of the day, so it stays.
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/surface.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWide = 96;     // pixels each way
constexpr int kSame = 1;      // of 255: two ways to the same number round differently
using Picture = std::vector<std::uint8_t>;
using Maps = SurfaceMaps<TextureId>;
using Use = PictureUse<TextureId>;
using Bytes = std::array<std::uint8_t, 4>;

// Two metres each way, and looks to the south, where the eye is. The picture lies on it once, its top above.
Shape sheet() {
    Shape out;
    for (const auto& [x, y] : {std::pair{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}) {
        out.corners.push_back({.at = {x, y, 0}, .normal = {0, 0, 1}, .texture = {(x + 1) / 2, (1 - y) / 2}, .along = {1, 0, 0, -1}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}
Shape laid(Shape shape, const std::function<std::array<float, 2>(float, float)>& where) {
    for (ShapeCorner& corner : shape.corners) {
        corner.texture = where(corner.texture[0], corner.texture[1]);
    }
    return shape;
}
std::array<float, 2> moved_by(const std::array<float, 6>& m, float u, float v) { return {m[0] * u + m[1] * v + m[2], m[3] * u + m[4] * v + m[5]}; }

// A picture of any kind, by its bytes.
struct Points {
    int width = 0, height = 0;
    std::vector<Bytes> all;
    const Bytes& at(int x, int y) const { return all[static_cast<std::size_t>(y * width + x)]; }
};
template <typename Kind>
Kind of(const Points& points) {
    Kind out;
    out.width = points.width, out.height = points.height;
    for (const Bytes& point : points.all) {
        out.rgba.insert(out.rgba.end(), point.begin(), point.end());
    }
    return out;
}
Points wide(const Points& few) {  // each point eight times as wide: in the middle of one nothing of the next is mixed in
    Points out{8 * few.width, 8 * few.height, {}};
    for (int i = 0; i < out.width * out.height; ++i) {
        out.all.push_back(few.at(i % out.width / 8, i / out.width / 8));
    }
    return out;
}
Points everywhere(const Bytes& point) { return {1, 1, {point}}; }

std::shared_ptr<const Daylight> day() {  // the sun stands behind the eye, a little to the right
    static const auto light = std::make_shared<const Daylight>(daylight_at(unit({0.3F, 0.45F, 0.85F})));
    return light;
}

struct Game {
    explicit Game(Card& card) : renderer(card, 1) {}
    Picture picture(const Shape& shape, const SurfaceMaterial& material, const Instance& how = {}, Place from = {0, 0, 3}) {
        const MeshId mesh = renderer.keep(shape);
        const MaterialId made = renderer.keep(material);
        Instance one = how;
        one.mesh = mesh, one.material = made;
        Snapshot snapshot;
        snapshot.day = light;
        CHECK(snapshot.add(one));
        Picture out = picture(snapshot, from);
        renderer.forget(mesh), renderer.forget(made);
        return out;
    }
    Picture picture(const Snapshot& snapshot, Place from = {0, 0, 3}) {
        // So wide that the sheet fills it exactly from three metres.
        renderer.draw(snapshot, std::array{View{.camera = Camera::looking(from, {0, 0, 0}, 2 * std::atan(1.0F / 3) * 57.29578F, kWide, kWide), .width = kWide, .height = kWide}});
        return renderer.rgb(ViewId{});
    }
    Picture first_picture(const Snapshot& snapshot) {  // as if there had been none before, whose colours are mixed in while edges are smoothed over time
        if (std::exchange(drawn, true)) {
            renderer.forget_view(ViewId{});
        }
        return picture(snapshot);
    }
    CardRenderer renderer;
    std::shared_ptr<const Daylight> light = day();
    bool drawn = false;  // by first_picture()
};
int furthest(const Picture& a, const Picture& b) {
    int most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}
// At a place of the picture, from 0 to 1 each way.
int apart(const Picture& a, const Picture& b, float right, float down) {
    const auto first = 3 * (static_cast<std::size_t>(down * kWide) * kWide + static_cast<std::size_t>(right * kWide));
    int most = 0;
    for (std::size_t i = first; i < first + 3; ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}
SurfaceMaterial with(const Maps& maps, const Surface& surface = {.red = 0.8F, .green = 0.7F, .blue = 0.6F}) { return {.surface = surface, .colour = {}, .relief = {}, .maps = maps}; }

// WHAT EACH PICTURE MEANS. A picture of two by two points against one number for all.

// Without pictures the numbers hold everywhere, and the sheet looks as one that says them the old way. Nothing that the old words said of these counts.
void test_factors(Card& card) {
    Game game(card);
    Maps maps;
    maps.rough = 0.3F, maps.metal = 0.6F, maps.glows = {0.1F, 0.02F, 0.3F};
    const Surface surface{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = 0.9F, .shines = {9, 9, 9}, .metal = 0, .holes = 0.9F};
    const Surface plain{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = 0.3F, .shines = {0.1F, 0.02F, 0.3F}, .metal = 0.6F};
    const int off = furthest(game.picture(sheet(), with(maps, surface)), game.picture(sheet(), {.surface = plain}));
    std::println("numbers without pictures: off by {}", off);
    CHECK(off <= kSame);
    // And glass. How much is there is asked of it only if it is said to be mixed.
    Surface glass = surface, plain_glass = plain;
    glass.clear = plain_glass.clear = 0.7F, glass.metal = plain_glass.metal = maps.metal = 0, plain_glass.holes = 0;
    const TextureId half = game.renderer.keep(of<Image>(everywhere({200, 220, 90, 128}))), whole = game.renderer.keep(of<Image>(everywhere({200, 220, 90, 255})));
    maps.colour.picture = half;
    const int glass_off = furthest(game.picture(sheet(), with(maps, glass)), game.picture(sheet(), {.surface = plain_glass, .colour = whole}));
    std::println("and glass: off by {}", glass_off);
    CHECK(glass_off <= kSame);
}

float light_in(std::uint8_t screen) { return light_of(screen); }

void test_meanings(Card& card) {
    Game game(card);
    constexpr std::array<std::array<float, 2>, 4> kMiddles{{{0.25F, 0.25F}, {0.75F, 0.25F}, {0.25F, 0.75F}, {0.75F, 0.75F}}};
    const Points numbers{2, 2, {{{9, 90, 0, 9}, {9, 255, 255, 9}, {9, 60, 200, 9}, {9, 200, 30, 9}}}}, colours{2, 2, {{{220, 60, 60, 255}, {60, 220, 60, 255}, {60, 60, 220, 255}, {250, 240, 60, 255}}}};
    Maps maps;
    maps.rough = 0.8F, maps.metal = 0.9F;
    maps.glows = {0.8F, 1.2F, 0.4F};
    const TextureId rough_metal = game.renderer.keep(of<NumberImage>(wide(numbers))), colour = game.renderer.keep(of<Image>(wide(colours)));
    int least = 255, most = 0;
    for (const std::string_view what : {"colour", "rough_metal", "glow"}) {
        Maps worn = maps;
        (what == "colour" ? worn.colour : what == "glow" ? worn.glow : worn.rough_metal).picture = what == "rough_metal" ? rough_metal : colour;
        const Picture seen = game.picture(sheet(), with(worn));
        Picture before;
        for (std::size_t i = 0; i < kMiddles.size(); ++i) {
            Surface same{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = 0.8F, .shines = maps.glows, .metal = 0.9F};
            if (what == "colour") {
                same.red *= light_in(colours.all[i][0]), same.green *= light_in(colours.all[i][1]), same.blue *= light_in(colours.all[i][2]);
            } else if (what == "glow") {
                for (std::size_t part = 0; part < 3; ++part) {
                    same.shines[part] *= light_in(colours.all[i][part]);
                }
            } else {
                same.rough *= static_cast<float>(numbers.all[i][1]) / 255, same.metal *= static_cast<float>(numbers.all[i][2]) / 255;
            }
            const Picture alone = game.picture(sheet(), {.surface = same});
            most = std::max(most, apart(seen, alone, kMiddles[i][0], kMiddles[i][1]));
            least = std::min(least, before.empty() ? 255 : furthest(alone, before));
            before = alone;
        }
    }
    std::println("colour, rough and metal, glow: off by {} at most, and from one point to the next they differ by {} at least", most, least);
    CHECK(most <= kSame && least > 5);
}

// Black that glows is a lamp and mirrors nothing, as ever; but not where a picture says which parts of it glow.
void test_black(Card& card) {
    Game game(card);
    Maps maps;
    maps.rough = 0.1F, maps.metal = 0, maps.glows = {0.1F, 0.1F, 0.1F};
    const Surface black{.red = 0, .green = 0, .blue = 0};
    const auto lamp = game.picture(sheet(), with(maps, black)), same = game.picture(sheet(), {.surface = {.red = 0, .green = 0, .blue = 0, .rough = 0.1F, .shines = {0.1F, 0.1F, 0.1F}}});
    maps.glow.picture = game.renderer.keep(of<Image>(everywhere({0, 0, 0, 255})));
    const auto dark = game.picture(sheet(), with(maps, black)), unlit = game.picture(sheet(), {.surface = {.red = 0, .green = 0, .blue = 0, .rough = 0.1F}});
    CHECK(furthest(lamp, same) == 0 && furthest(dark, unlit) <= kSame && furthest(dark, lamp) > 5);
}

// WHICH WAY IT LOOKS. A sheet whose picture leans its normal against one whose corners say that normal themselves.
Shape leaning(Vec3 normal, Vec3 right, float turns) {
    Shape out = sheet();
    for (ShapeCorner& corner : out.corners) {
        corner.normal = normal, corner.along = {right.x, right.y, right.z, turns};
    }
    return out;
}
NumberImage as_normals(Points points) {
    NumberImage out = of<NumberImage>(points);
    out.kind = NumberImage::Kind::normals;
    return out;
}
std::uint8_t byte_of(float part) { return static_cast<std::uint8_t>(std::lround((part * 0.5F + 0.5F) * 255)); }
float part_of(std::uint8_t byte) { return static_cast<float>(byte) / 255 * 2 - 1; }

void test_normals(Card& card) {
    Game game(card);
    Maps maps;
    maps.rough = 0.4F, maps.metal = 0;
    const Vec3 out{0, 0, 1};
    const Picture flat = game.picture(sheet(), with(maps));
    int most = 0, least = 255;
    for (const Vec3 right : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{-0.6F, 0.8F, 0}}) {
        for (const float turns : {1.0F, -1.0F}) {
            for (const auto& [x, y] : {std::pair{0.4F, 0.0F}, {0.0F, 0.4F}, {-0.3F, 0.3F}, {0.3F, -0.85F}}) {  // the last leans further than 45 degrees
                for (const float scale : {1.0F, 0.5F, 2.0F, -1.0F}) {
                    const Bytes point{byte_of(x), byte_of(y), byte_of(std::sqrt(1 - x * x - y * y)), 255};
                    const Vec3 told = unit({part_of(point[0]), part_of(point[1]), part_of(point[2])});
                    // y is up on the picture, and a corner says where down is.
                    const Vec3 normal = unit(right * (told.x * scale) - cross(out, right) * (turns * told.y * scale) + out * told.z);
                    const Picture wanted = game.picture(leaning(normal, right, turns), with(maps));
                    Maps worn = maps;
                    worn.normal_scale = scale, worn.normals.picture = game.renderer.keep(as_normals(everywhere(point)));
                    most = std::max(most, furthest(wanted, game.picture(leaning(out, right, turns), with(worn))));
                    least = std::min(least, furthest(wanted, flat));
                    game.renderer.forget(worn.normals.picture);
                }
            }
        }
    }
    std::println("a picture that leans is off by {} at most from a sheet that leans; from a flat one these differ by {} at least", most, least);
    CHECK(most <= 2 && least > 3);  // the card keeps x and y as bytes of its own, and a steep normal makes more of what they lose
    // Varnish stays smooth above it, as above a relief that says the same slopes.
    const Surface varnished{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = 0.4F, .varnish = 1, .varnish_rough = 0.1F};
    const TextureId relief = game.renderer.keep(Relief{1, 1, {byte_of_slope(0.5F), byte_of_slope(-0.3F), 0, 255}});
    const Vec3 same = unit({-0.5F, -0.3F, 1});
    maps.normals.picture = game.renderer.keep(as_normals(everywhere({byte_of(same.x), byte_of(same.y), byte_of(same.z), 255})));
    const Picture smooth = game.picture(sheet(), {.surface = varnished, .colour = {}, .relief = relief});
    const int under = furthest(smooth, game.picture(sheet(), with(maps, varnished)));
    std::println("under varnish: off by {}", under);
    CHECK(under <= 2);
    maps.normals.picture = game.renderer.keep(as_normals(everywhere({128, 128, 255, 255})));
    CHECK(furthest(flat, game.picture(sheet(), with(maps))) <= kSame);
    maps.normals.picture = game.renderer.keep(as_normals(everywhere({230, 60, 200, 255}))), maps.normal_scale = 0;
    CHECK(furthest(flat, game.picture(sheet(), with(maps))) == 0);
}

// Points that lean to the right and to the left by turns, many of them in each pixel: they look as a level surface that is as much rougher.
void test_from_afar(Card& card) {
    Game game(card);
    for (const float scale : {1.0F, 0.5F}) {
        constexpr float kLeans = 0.28F;
        constexpr int kEdge = 256;
        Points ridges{kEdge, kEdge, {}};
        for (int i = 0; i < kEdge * kEdge; ++i) {
            ridges.all.push_back({byte_of(i % 2 == 0 ? kLeans : -kLeans), 128, byte_of(std::sqrt(1 - kLeans * kLeans)), 255});
        }
        Maps maps;
        maps.rough = 0.3F, maps.metal = 1, maps.normal_scale = scale;
        const Shape fine = laid(sheet(), [](float u, float v) { return std::array{16 * u, 16 * v}; });
        const Picture smooth = game.picture(fine, with(maps));
        const float slope = scale * kLeans / std::sqrt(1 - kLeans * kLeans);
        Maps rougher = maps;
        rougher.rough = std::pow(std::pow(maps.rough, 4.0F) + slope * slope, 0.25F);
        const Picture wanted = game.picture(fine, with(rougher));
        maps.normals.picture = game.renderer.keep(as_normals(ridges));
        const int off = furthest(wanted, game.picture(fine, with(maps)));
        std::println("fine ridges on a surface of roughness {} look like {:.2f}: off by {} at most, and from the smooth one by {}", maps.rough, rougher.rough, off, furthest(wanted, smooth));
        CHECK(off <= 2 && furthest(wanted, smooth) > 30);
    }
}

// WHERE EACH PICTURE LIES: the same for all of them.
std::shared_ptr<const Daylight> behind() {  // the sun stands behind the sheet, so that all of its light comes from around
    static const auto light = std::make_shared<const Daylight>(daylight_at(unit({0.3F, 0.45F, -0.85F})));
    return light;
}
struct Slot {
    std::string_view name;
    Use Maps::*use;
    std::function<TextureId(CardRenderer&, const Points&)> keep;
    Points points;  // two by two
    Maps base(Game& game) const;  // in which it is seen well, and the light for that
};
std::vector<Slot> slots() {
    const auto colours = [](CardRenderer& renderer, const Points& points) { return renderer.keep(of<Image>(points)); };
    const auto shares = [](CardRenderer& renderer, const Points& points) { return renderer.keep(of<NumberImage>(points)); };
    const auto normals = [](CardRenderer& renderer, const Points& points) { return renderer.keep(as_normals(points)); };
    return {{"normals", &Maps::normals, normals, {2, 2, {{{220, 128, 216, 0}, {50, 128, 228, 0}, {128, 215, 220, 0}, {128, 40, 221, 0}}}}},
            {"colour", &Maps::colour, colours, {2, 2, {{{220, 60, 60, 255}, {60, 220, 60, 255}, {60, 60, 220, 255}, {250, 240, 60, 255}}}}},
            {"rough_metal", &Maps::rough_metal, shares, {2, 2, {{{0, 40, 0, 0}, {0, 255, 0, 0}, {0, 90, 255, 0}, {0, 200, 128, 0}}}}},
            {"shade", &Maps::shade, shares, {2, 2, {{{0, 9, 9, 9}, {255, 9, 9, 9}, {90, 9, 9, 9}, {160, 9, 9, 9}}}}},
            {"glow", &Maps::glow, colours, {2, 2, {{{220, 60, 60, 255}, {60, 220, 60, 255}, {60, 60, 220, 255}, {250, 240, 60, 255}}}}}};
}
Maps base() {
    Maps maps;
    maps.rough = 0.8F, maps.metal = 0.9F, maps.glows = {0.8F, 1.2F, 0.4F};
    return maps;
}

Maps Slot::base(Game& game) const {
    Maps out = ::base();
    game.light = name == "shade" ? behind() : day();
    out.glows = name == "shade" ? std::array<float, 3>{} : out.glows;
    return out;
}

void test_places(Card& card) {
    Game game(card);
    const std::array<float, 6> turned{0.6F, -0.5F, 0.3F, 0.4F, 0.7F, -0.2F};
    for (const Slot& slot : slots()) {
        Maps maps = slot.base(game);
        Use& use = maps.*slot.use;
        use.picture = slot.keep(game.renderer, slot.points);
        const Shape by_corners = laid(sheet(), [&](float u, float v) { return moved_by(turned, u, v); });
        const Picture wanted = game.picture(by_corners, with(maps)), straight = game.picture(sheet(), with(maps));
        use.moved = turned;
        const int moved = furthest(game.picture(sheet(), with(maps)), wanted);
        // The second set of places, where the first says something else. And then the first again, which the second must not touch.
        use.moved = {1, 0, 0, 0, 1, 0}, use.set = 1;
        Shape twice = laid(sheet(), [](float u, float v) { return std::array{3 * v, u}; });
        for (const ShapeCorner& corner : by_corners.corners) {
            twice.extra.push_back({.texture = corner.texture});
        }
        const int second = furthest(game.picture(twice, with(maps)), wanted);
        // The set that is asked for is moved as well.
        use.moved = turned;
        Shape unmoved = laid(sheet(), [](float, float) { return std::array{0.1F, 0.1F}; });
        for (const ShapeCorner& corner : sheet().corners) {
            unmoved.extra.push_back({.texture = corner.texture});
        }
        const int both = furthest(game.picture(unmoved, with(maps)), wanted);
        use.set = 0, use.moved = {1, 0, 0, 0, 1, 0};
        Shape first = twice;
        std::ranges::transform(sheet().corners, first.corners.begin(), [](const ShapeCorner& corner) { return corner; });
        const int untouched = furthest(game.picture(first, with(maps)), straight);
        std::println("{}: moved off by {}, by the second set {}, by both {}, and the first beside it {}; what is moved differs by {}", slot.name, moved, second, both, untouched, furthest(wanted, straight));
        CHECK(moved <= kSame && second <= kSame && both <= kSame && untouched == 0 && furthest(wanted, straight) > 20);
    }
}

// Three times the picture each way, beginning one before it, against a picture in which that is written out.
void test_edges(Card& card) {
    Game game(card);
    const auto beyond = [](PictureEdge edge, int at) {  // which of the two points lies there
        switch (edge) {
            case PictureEdge::repeats: return ((at % 2) + 2) % 2;
            case PictureEdge::mirrored: return ((at % 4) + 4) % 4 < 2 ? ((at % 4) + 4) % 4 : 3 - ((at % 4) + 4) % 4;
            case PictureEdge::ends: break;
        }
        return std::clamp(at, 0, 1);
    };
    constexpr std::array kAll{PictureEdge::repeats, PictureEdge::mirrored, PictureEdge::ends};
    for (const Slot& slot : slots()) {
        Maps maps = slot.base(game);
        Use& use = maps.*slot.use;
        const TextureId small = slot.keep(game.renderer, wide(slot.points));
        int most = 0, least = 255;
        for (const PictureEdge across : kAll) {
            for (const PictureEdge down : kAll) {
                use.picture = small, use.across = across, use.down = down;
                const Picture seen = game.picture(laid(sheet(), [](float u, float v) { return std::array{3 * u - 1, 3 * v - 1}; }), with(maps));
                Points all{6, 6, {}};
                for (int i = 0; i < 36; ++i) {
                    all.all.push_back(slot.points.at(beyond(across, i % 6 - 2), beyond(down, i / 6 - 2)));
                }
                use = {.picture = slot.keep(game.renderer, wide(all))};
                const Picture wanted = game.picture(sheet(), with(maps));
                game.renderer.forget(use.picture);
                for (int i = 0; i < 36; ++i) {
                    most = std::max(most, apart(seen, wanted, (static_cast<float>(i % 6) + 0.5F) / 6, (static_cast<float>(i / 6) + 0.5F) / 6));
                }
                use = {.picture = small};  // as it would be without any rule: it repeats
                least = across == PictureEdge::repeats && down == across ? least : std::min(least, furthest(wanted, game.picture(laid(sheet(), [](float u, float v) { return std::array{3 * u - 1, 3 * v - 1}; }), with(maps))));
            }
        }
        std::println("{}: beyond its edges off by {} at most, where another rule makes {} at least", slot.name, most, least);
        CHECK(most <= kSame && least > 5);
    }
    // One picture, used twice with different rules in one material and by two materials in one picture of the view.
    game.light = day();
    const Slot slot = slots()[1];
    const TextureId both = slot.keep(game.renderer, slot.points);
    Maps one = base(), other = base();
    one.colour.picture = one.glow.picture = other.colour.picture = both;
    one.colour.across = PictureEdge::ends, other.colour.across = PictureEdge::mirrored;
    const Shape wide = laid(sheet(), [](float u, float v) { return std::array{3 * u - 1, v}; });
    const MeshId mesh = game.renderer.keep(wide);
    const auto seen_with = [&](const Maps& left, const Maps& right) {
        const MaterialId a = game.renderer.keep(with(left)), b = game.renderer.keep(with(right));
        Snapshot snapshot;
        snapshot.day = day();
        snapshot.add({.at = {-0.5, 0, 0}, .size = {0.5F, 1, 1}, .mesh = mesh, .material = a});
        snapshot.add({.at = {0.5, 0, 0}, .size = {0.5F, 1, 1}, .mesh = mesh, .material = b});
        const Picture out = game.picture(snapshot);
        game.renderer.forget(a), game.renderer.forget(b);
        return out;
    };
    const Picture mixed = seen_with(one, other), left = seen_with(one, one), right = seen_with(other, other);
    for (const float down : {0.25F, 0.75F}) {
        for (const float across : {0.03F, 0.2F, 0.45F}) {
            CHECK(apart(mixed, left, across, down) == 0 && apart(mixed, right, across + 0.5F, down) == 0);
        }
    }
}

// HOW MUCH LIGHT ARRIVES. By a day whose sky is black nothing comes from around, so what is wholly in the shade by any day looks as it does then.
void test_shade(Card& card) {
    Game game(card);
    const auto black_sky = [] {
        Daylight dark = *day();
        std::ranges::fill(dark.sky_light, Vec3{});
        std::ranges::fill(dark.sky, std::array<float, 4>{});
        dark.clear_sky_light = dark.clouds_see = {};
        soften(dark);
        return std::make_shared<const Daylight>(dark);
    }();
    for (const auto& [rough, varnish] : {std::pair{0.8F, 0.0F}, {0.3F, 0.0F}, {0.8F, 1.0F}}) {  // what varnish mirrors arrives no more than the rest
        const Surface surface{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .varnish = varnish, .varnish_rough = 0.3F};
        Maps maps = base();
        maps.rough = rough, maps.metal = 0.5F, maps.glows = {};
        const Picture open = game.picture(sheet(), with(maps, surface)), only_sun = [&] {
            const auto before = std::exchange(game.light, black_sky);
            Picture out = game.picture(sheet(), with(maps, surface));
            game.light = before;
            return out;
        }();
        const auto shaded = [&](std::uint8_t share, float strength) {
            Maps worn = maps;
            worn.shade.picture = game.renderer.keep(of<NumberImage>(everywhere({share, 7, 7, 7}))), worn.shade_strength = strength;
            return game.picture(sheet(), with(worn, surface));
        };
        const int closed = furthest(shaded(0, 1), only_sun), whole = furthest(shaded(255, 1), open), weak = furthest(shaded(0, 0), open), half = furthest(shaded(0, 0.498039F), shaded(128, 1));
        std::println("shade at roughness {} with {} of varnish: closed off by {}, open {}, without strength {}, half of each {}; it takes away {}", rough, varnish, closed, whole, weak, half, furthest(open, only_sun));
        CHECK(closed <= kSame && whole == 0 && weak == 0 && half <= kSame && furthest(open, only_sun) > 5 && furthest(shaded(128, 1), open) > 2);
    }
}

// The colour of the corners is light already, and is multiplied in.
Shape tinted(Shape shape, const std::array<Bytes, 4>& colours) {
    shape.extra.resize(shape.corners.size());
    for (std::size_t i = 0; i < shape.extra.size(); ++i) {
        shape.extra[i].colour = colours[i];
    }
    return shape;
}
Shape tinted(Shape shape, const Bytes& colour) { return tinted(std::move(shape), {colour, colour, colour, colour}); }

void test_corner_colours(Card& card) {
    Game game(card);
    const Maps maps = base();
    const Bytes tint{51, 204, 102, 77};
    const int off = furthest(game.picture(tinted(sheet(), tint), with(maps)), game.picture(sheet(), with(maps, {.red = 0.8F * 0.2F, .green = 0.7F * 0.8F, .blue = 0.6F * 0.4F})));
    // From corner to corner it runs evenly: in the middle of an edge it is the mean.
    const Picture runs = game.picture(tinted(sheet(), {{{255, 255, 255, 255}, {51, 51, 51, 255}, {51, 51, 51, 255}, {255, 255, 255, 255}}}), with(maps)), mean = game.picture(tinted(sheet(), Bytes{153, 153, 153, 255}), with(maps));
    std::println("colours of corners: off by {}, and halfway by {}", off, apart(runs, mean, 0.5F, 0.7F));
    CHECK(off <= kSame && apart(runs, mean, 0.5F, 0.7F) <= 2 && apart(runs, mean, 0.1F, 0.7F) > 5);
    // Whoever has no maps knows nothing of them, as of all that stands in ShapeExtra.
    CHECK(furthest(game.picture(tinted(sheet(), tint), {}), game.picture(sheet(), {})) == 0);
}

// HOW MUCH IS THERE. Before a wall of another colour.
struct Before {
    explicit Before(Game& of) : game(of), wall(of.renderer.keep(sheet())), paint(of.renderer.keep({.surface = {.red = 0.1F, .green = 0.3F, .blue = 0.9F}})) {}
    Snapshot empty() const {
        Snapshot out;
        out.day = day();
        out.add({.at = {0, 0, -1}, .size = {3, 3, 1}, .mesh = wall, .material = paint});
        return out;
    }
    Picture picture(const Shape& shape, const SurfaceMaterial& material, Quat turn = {}) {
        const MeshId mesh = game.renderer.keep(shape);
        const MaterialId made = game.renderer.keep(material);
        Snapshot snapshot = empty();
        snapshot.add({.at = {}, .turn = turn, .mesh = mesh, .material = made, .id = InstanceId{9}});  // so while edges are smoothed over time the programs for what moves draw it
        Picture out = game.first_picture(snapshot);
        game.renderer.forget(mesh), game.renderer.forget(made);
        return out;
    }
    Game& game;
    MeshId wall;
    MaterialId paint;
};

void test_cut(Card& card) {
    for (const bool smooth : {false, true}) {
        Game game(card);
        game.renderer.smooth_over_time(smooth);
        Before before(game);
        const Picture nothing = game.first_picture(before.empty());
        Maps maps = base();
        const Picture solid = before.picture(sheet(), with(maps));
        const auto there = [&](const Shape& shape, const Maps& worn) {  // on the left and on the right: 1 if the sheet is there, 0 if the wall is seen, -1 for anything else
            const Picture seen = before.picture(shape, with(worn));
            std::array<int, 2> out{};
            for (int side = 0; side < 2; ++side) {
                const float right = 0.25F + 0.5F * static_cast<float>(side);
                out[static_cast<std::size_t>(side)] = apart(seen, solid, right, 0.5F) <= kSame ? 1 : apart(seen, nothing, right, 0.5F) <= kSame ? 0 : -1;
            }
            return out;
        };
        using Two = std::array<int, 2>;
        const TextureId halves = game.renderer.keep(of<Image>(wide({2, 1, {{{255, 255, 255, 100}, {255, 255, 255, 160}}}})));
        maps.colour.picture = halves;
        CHECK((there(sheet(), maps) == Two{1, 1}));  // solid: nobody asks
        maps.alpha = SurfaceAlpha::cut;
        CHECK((there(sheet(), maps) == Two{0, 1}));
        maps.cut_at = 0.3F;
        CHECK((there(sheet(), maps) == Two{1, 1}));
        maps.cut_at = 100 / 255.0F;  // as much as it says is enough
        CHECK((there(sheet(), maps) == Two{1, 1}));
        maps.cut_at = 0.7F;
        CHECK((there(sheet(), maps) == Two{0, 0}));
        maps.cut_at = 0;
        CHECK((there(sheet(), maps) == Two{1, 1}));
        maps.cut_at = 0.5F, maps.opacity = 0.7F;  // of 0.63 are left 0.44
        CHECK((there(sheet(), maps) == Two{0, 0}));
        maps.cut_at = 0.3F;
        CHECK((there(sheet(), maps) == Two{0, 1}));
        maps.opacity = 1, maps.cut_at = 0.5F;
        CHECK((there(tinted(sheet(), Bytes{255, 255, 255, 180}), maps) == Two{0, 0}));  // and by the corners
        CHECK((there(tinted(sheet(), Bytes{255, 255, 255, 230}), maps) == Two{0, 1}));
        maps.colour.moved = {1, 0, 0.5F, 0, 1, 0};  // the place as well
        CHECK((there(sheet(), maps) == Two{1, 0}));
        maps.colour.moved = {1, 0, 0, 0, 1, 0}, maps.colour.set = 1;
        Shape second = laid(sheet(), [](float, float) { return std::array{0.1F, 0.1F}; });
        for (const ShapeCorner& corner : sheet().corners) {
            second.extra.push_back({.texture = {corner.texture[0] + 0.5F, corner.texture[1]}});
        }
        CHECK((there(second, maps) == Two{1, 0}));
        maps = base(), maps.alpha = SurfaceAlpha::cut, maps.opacity = maps.cut_at = 0.5F;  // as much as it says, to the last bit
        CHECK((there(sheet(), maps) == Two{1, 1}));
    }
    std::println("what is cut is there or not, as it should be");
}

// Two things that only glow, one before the other: what is mixed of them can be worked out.
void test_mixed(Card& card) {
    Game game(card);
    const MeshId flat = game.renderer.keep(sheet());
    const std::array<float, 3> back{0.6F, 0.1F, 0.2F}, front{0.1F, 0.7F, 0.3F};
    const auto lamp = [](const std::array<float, 3>& shines) { return SurfaceMaterial{.surface = {.red = 0, .green = 0, .blue = 0, .shines = shines}}; };
    const MaterialId behind = game.renderer.keep(lamp(back));
    const auto over_it = [&](const Shape& shape, const SurfaceMaterial& material) {
        const MeshId mesh = game.renderer.keep(shape);
        const MaterialId made = game.renderer.keep(material);
        Snapshot snapshot;
        snapshot.day = day();
        snapshot.add({.at = {0, 0, -0.5}, .size = {2, 2, 1}, .mesh = flat, .material = behind});
        snapshot.add({.at = {}, .mesh = mesh, .material = made});
        const Picture out = game.picture(snapshot);
        game.renderer.forget(mesh), game.renderer.forget(made);
        return out;
    };
    int most = 0;
    for (const auto& [opacity, picture, corner] : {std::tuple{0.25F, 255, 255}, {1.0F, 64, 255}, {1.0F, 255, 64}, {0.5F, 128, 255}, {0.0F, 255, 255}, {1.0F, 255, 255}}) {
        Maps maps;
        maps.alpha = SurfaceAlpha::mixed, maps.opacity = opacity, maps.glows = front;
        maps.colour.picture = game.renderer.keep(of<Image>(everywhere({255, 255, 255, static_cast<std::uint8_t>(picture)})));
        const float there = opacity * static_cast<float>(picture) / 255 * static_cast<float>(corner) / 255;
        std::array<float, 3> sum{};
        for (std::size_t i = 0; i < 3; ++i) {
            sum[i] = front[i] * there + back[i] * (1 - there);
        }
        most = std::max(most, furthest(over_it(tinted(sheet(), Bytes{255, 255, 255, static_cast<std::uint8_t>(corner)}), with(maps, {.red = 0, .green = 0, .blue = 0})), game.picture(sheet(), lamp(sum))));
    }
    std::println("mixed: off by {} at most", most);
    CHECK(most <= 2);
    // All of it is there: it looks as if it were solid, varnish and all. Nothing of it is: it does not even mirror, as glass would.
    Maps maps = base();
    maps.glows = {}, maps.rough = 0.1F;
    const Surface varnished{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .varnish = 1, .varnish_rough = 0.1F};
    const Picture solid = over_it(sheet(), with(maps, varnished)), nothing = over_it(sheet(), {.surface = {.red = 0, .green = 0, .blue = 0, .shines = back}});
    maps.alpha = SurfaceAlpha::mixed;
    CHECK(furthest(over_it(sheet(), with(maps, varnished)), solid) <= kSame);
    maps.opacity = 0;
    CHECK(furthest(over_it(sheet(), with(maps, varnished)), nothing) <= kSame);
}

// A sheet that is turned round looks as one that was made the other way round, with its right on the left.
void test_sides(Card& card, bool smooth) {
    Game game(card);
    game.renderer.smooth_over_time(smooth);
    Before before(game);
    const Quat back = turn_about({0, 1, 0}, 3.14159265F);
    const Picture nothing = game.first_picture(before.empty());
    for (const SurfaceAlpha alpha : {SurfaceAlpha::solid, SurfaceAlpha::cut, SurfaceAlpha::mixed}) {
        Maps maps = base();
        maps.rough = 0.4F, maps.metal = 0.3F, maps.glows = {}, maps.alpha = alpha, maps.cut_at = 0.1F;
        maps.colour.picture = slots()[1].keep(game.renderer, slots()[1].points);
        CHECK(furthest(before.picture(sheet(), with(maps), back), nothing) == 0);
        const Picture front = before.picture(sheet(), with(maps));
        maps.both_sides = true;
        CHECK(furthest(before.picture(sheet(), with(maps)), front) == 0);
        // Seen from behind, the picture's right is on the left.
        const Shape mirrored = laid(sheet(), [](float u, float v) { return std::array{1 - u, v}; });
        const int off = furthest(before.picture(sheet(), with(maps), back), before.picture(mirrored, with(maps)));
        // And what leans out of the front leans the other way at the back: there and back again, for right is left there.
        Maps worn = maps;
        worn.normals.picture = game.renderer.keep(as_normals(everywhere({byte_of(0.4F), byte_of(0.3F), byte_of(std::sqrt(0.75F)), 255})));
        const Vec3 told = unit({part_of(byte_of(0.4F)), part_of(byte_of(0.3F)), part_of(byte_of(std::sqrt(0.75F)))});
        // x goes to the left from there and all of it is turned round: (-x, y, -z) times -1.
        const Shape leans = laid(leaning({told.x, -told.y, told.z}, {1, 0, 0}, -1), [](float u, float v) { return std::array{1 - u, v}; });
        const int bumps = furthest(before.picture(sheet(), with(worn), back), before.picture(leans, with(maps)));
        std::println("the back of what is {}: off by {}, and with bumps by {}", alpha == SurfaceAlpha::solid ? "solid" : alpha == SurfaceAlpha::cut ? "cut" : "mixed", off, bumps);
        CHECK(off <= kSame && bumps <= 2 && furthest(front, nothing) > 20);
    }
    // Where both sides of something mixed lie before each other, the one behind comes first.
    Shape two = sheet();
    const Shape other = sheet();
    for (ShapeCorner corner : other.corners) {  // the same a little behind, and looking away; it is the first in the list of triangles in one and the last in the other
        corner.at.z = -0.3F, corner.normal = {0, 0, -1};
        two.corners.push_back(corner);
    }
    two.triangles = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6};
    Shape turned = two;
    turned.triangles = {4, 6, 5, 4, 7, 6, 0, 1, 2, 0, 2, 3};
    Maps maps = base();
    maps.alpha = SurfaceAlpha::mixed, maps.opacity = 0.5F, maps.both_sides = true;
    CHECK(furthest(before.picture(two, with(maps)), before.picture(turned, with(maps))) == 0);
    const int layers = furthest(before.picture(two, with(maps)), before.picture(sheet(), with(maps)));
    std::println("what stands behind shows through what stands before: {}", layers);
    CHECK(layers > 3);
}

// SHADOWS. The sun stands behind the eye, and a sheet that only throws a shadow hangs between it and a wall.
struct Shadows {
    explicit Shadows(Card& card) : game(card), wall(game.renderer.keep(sheet())), sheet_is(game.renderer.keep(sheet())), white(game.renderer.keep(SurfaceMaterial{})) { game.renderer.look(ViewId{}, {.shadows = ShadowQuality::normal}); }
    Picture picture(MeshId mesh, MaterialId material, std::uint64_t stays = 0) {
        Snapshot snapshot;
        snapshot.day = game.light;
        snapshot.add({.at = {0, 0, -1}, .size = {3, 3, 1}, .mesh = wall, .material = white});
        snapshot.add({.at = {0.18, 0.27, -0.5}, .mesh = mesh, .material = material, .id = InstanceId{5}, .only_shadow = true, .stays = stays});  // so that its shadow falls into the middle
        for (int i = 0; stays != 0 && i < 3; ++i) {  // the shadow of what stays is drawn anew beside the pictures, and shown when it is done
            game.picture(snapshot);
        }
        return game.picture(snapshot);
    }
    Picture by_lamp(MeshId mesh, MaterialId material) {
        Snapshot snapshot;
        snapshot.day = behind();
        snapshot.add(Lamp{.at = {0, 0, 1.5}, .light = {4, 4, 4}, .reach = 9, .shadows = true});
        snapshot.add({.at = {0, 0, -1}, .size = {3, 3, 1}, .mesh = wall, .material = white});
        snapshot.add({.at = {0, 0, -0.5}, .mesh = mesh, .material = material, .only_shadow = true});
        return game.picture(snapshot);
    }
    Game game;
    MeshId wall, sheet_is;
    MaterialId white;
};

void test_shadows(Card& card) {
    Shadows at(card);
    CardRenderer& renderer = at.game.renderer;
    const MaterialId solid = at.white;
    Shape half = sheet();  // its right half
    for (ShapeCorner& corner : half.corners) {
        corner.at.x = std::max(corner.at.x, 0.0F);
    }
    const MeshId none_is = renderer.keep(Shape{});
    const Picture whole = at.picture(at.sheet_is, solid), right = at.picture(renderer.keep(half), solid), none = at.picture(none_is, solid);
    constexpr std::array<std::array<float, 2>, 4> kPoints{{{0.3F, 0.3F}, {0.3F, 0.7F}, {0.7F, 0.3F}, {0.7F, 0.7F}}};
    const auto same = [&](const Picture& a, const Picture& b) { return std::ranges::all_of(kPoints, [&](const auto& p) { return apart(a, b, p[0], p[1]) <= kSame; }); };
    CHECK(apart(whole, none, 0.3F, 0.3F) > 20 && apart(right, none, 0.3F, 0.3F) <= kSame && apart(right, whole, 0.7F, 0.7F) <= kSame && apart(right, none, 0.7F, 0.7F) > 20);
    const TextureId halves = renderer.keep(of<Image>(wide({2, 1, {{{255, 255, 255, 100}, {255, 255, 255, 160}}}})));
    {  // that of a lamp
        Maps maps = base();
        maps.colour.picture = halves, maps.alpha = SurfaceAlpha::cut;
        const Picture all = at.by_lamp(at.sheet_is, solid), right_half = at.by_lamp(renderer.keep(half), solid), cut = at.by_lamp(at.sheet_is, renderer.keep(with(maps)));
        CHECK(same(cut, right_half) && !same(cut, all));
    }
    for (const std::uint64_t stays : {0, 3}) {
        Maps maps = base();
        maps.colour.picture = halves;
        const MaterialId changes = renderer.keep(with(maps));
        const auto look = [&](const Maps& to) {  // in the middle of all, as a game would
            renderer.change(changes, with(to));
            return at.picture(at.sheet_is, changes, stays);
        };
        CHECK(same(at.picture(at.sheet_is, changes, stays), whole));
        maps.alpha = SurfaceAlpha::cut;
        CHECK(same(look(maps), right));
        maps.cut_at = 0.3F;
        CHECK(same(look(maps), whole));
        maps.cut_at = 0.5F, maps.opacity = 0.7F;
        CHECK(same(look(maps), none));
        maps.opacity = 1;
        CHECK(same(look(maps), right));
        maps.colour.moved = {1, 0, 0.5F, 0, 1, 0};
        const Picture left = look(maps);
        CHECK(apart(left, whole, 0.3F, 0.3F) <= kSame && apart(left, none, 0.7F, 0.7F) <= kSame);
        maps.colour.moved = {1, 0, 0, 0, 1, 0};
        CHECK(same(look(maps), right));
        renderer.change(halves, of<Image>(everywhere({255, 255, 255, 10})));  // and its picture
        CHECK(same(at.picture(at.sheet_is, changes, stays), none));
        renderer.change(halves, of<Image>(wide({2, 1, {{{255, 255, 255, 100}, {255, 255, 255, 160}}}})));
        CHECK(same(at.picture(at.sheet_is, changes, stays), right));
        CHECK(same(at.picture(renderer.keep(tinted(sheet(), Bytes{255, 255, 255, 180})), changes, stays), none));
        // What is mixed takes as much of the light as is there of it.
        maps = base(), maps.alpha = SurfaceAlpha::mixed;
        CHECK(same(look(maps), whole));
        maps.opacity = 0;
        CHECK(same(look(maps), none));
        maps.opacity = 0.5F;
        const Picture some = look(maps);
        Daylight half_a_sun = *day();
        half_a_sun.sun_light = half_a_sun.sun_light * 0.5F;
        at.game.light = std::make_shared<const Daylight>(half_a_sun);
        const Picture wanted = at.picture(none_is, solid);
        at.game.light = day();
        const auto mean = [](const Picture& all) {
            double sum = 0;
            for (std::size_t y = 30; y < 66; ++y) {
                for (std::size_t x = 30; x < 66; ++x) {
                    sum += all[3 * (y * kWide + x)];
                }
            }
            return sum / (36 * 36);
        };
        std::println("the shadow of half a sheet: {:.1f}, and with half a sun {:.1f}; with all of it {:.1f}, with none {:.1f}", mean(some), mean(wanted), mean(none), mean(whole));
        CHECK(std::abs(mean(some) - mean(wanted)) < 4);
        renderer.forget(changes);
    }
}

// Two pictures beside each other on one surface, each where its own words say: no one's place is taken for another's.
void test_side_by_side(Card& card) {
    Game game(card);
    const std::vector<Slot> all = slots();
    const auto shifted = [](std::size_t i) { return std::array<float, 6>{1, 0, 0.5F * static_cast<float>(i % 2), 0, 1, 0.5F * static_cast<float>(i / 2 % 2)}; };
    Maps moved = base(), written = base();
    for (std::size_t i = 0; i < all.size(); ++i) {
        (moved.*all[i].use) = {.picture = all[i].keep(game.renderer, all[i].points), .moved = shifted(i)};
        Points other = all[i].points;  // by half of it each way is by one point
        for (int k = 0; k < 4; ++k) {
            other.all[static_cast<std::size_t>(k)] = all[i].points.at((k % 2 + static_cast<int>(i % 2)) % 2, (k / 2 + static_cast<int>(i / 2 % 2)) % 2);
        }
        (written.*all[i].use).picture = all[i].keep(game.renderer, other);
    }
    const int off = furthest(game.picture(sheet(), with(moved)), game.picture(sheet(), with(written)));
    std::println("all pictures at once, each moved by itself: off by {}", off);
    CHECK(off <= kSame);
}

// A person of bones, or a thing that says who it is, goes other ways through the card.
void test_other_ways(Card& card) {
    Game game(card);
    Maps maps = base();
    maps.colour = {.picture = slots()[1].keep(game.renderer, slots()[1].points), .set = 1};
    Shape shape = laid(sheet(), [](float, float) { return std::array{0.25F, 0.25F}; });
    for (const ShapeCorner& corner : sheet().corners) {
        shape.extra.push_back({.texture = corner.texture});
    }
    const Picture wanted = game.picture(shape, with(maps));
    Shape bends = shape;
    bends.skin.resize(bends.corners.size());
    const std::array<Placement, 1> bones{placement(Transform{}, Place{})};
    CHECK(furthest(game.picture(bends, with(maps), {.at = {}, .bones = bones}), wanted) <= kSame);
    Game smooth(card);
    smooth.renderer.smooth_over_time(true);  // after the first material with pictures, and before one
    maps.colour.picture = slots()[1].keep(smooth.renderer, slots()[1].points);
    const Picture still = smooth.picture(shape, with(maps)), moving = smooth.picture(shape, with(maps), {.at = {}, .id = InstanceId{7}});
    game.renderer.smooth_over_time(true);
    maps.colour.picture = slots()[1].keep(game.renderer, slots()[1].points);
    const Picture later = game.picture(shape, with(maps), {.at = {}, .id = InstanceId{7}});
    for (const float right : {0.25F, 0.75F}) {
        CHECK(apart(still, wanted, right, 0.25F) <= kSame && apart(moving, wanted, right, 0.25F) <= kSame && apart(later, wanted, right, 0.75F) <= kSame);
    }
}

// A wall behind the eye in a mirror before it. It is drawn for that by a program of its own.
void test_in_mirrors(Card& card) {
    Game game(card);
    const MeshId flat = game.renderer.keep(sheet());
    const MaterialId mirror = game.renderer.keep({.surface = {.red = 1, .green = 1, .blue = 1, .rough = 0.02F, .metal = 1}});
    const auto seen = [&](const Shape& shape, const SurfaceMaterial& material) {
        const MeshId mesh = game.renderer.keep(shape);
        const MaterialId made = game.renderer.keep(material);
        Snapshot snapshot;
        snapshot.day = game.light;
        snapshot.mirror_around(MirrorBox{.from = {0, 0, 3}, .low = {-6, -6, -1}, .high = {6, 6, 6}});
        snapshot.add({.at = {}, .mesh = flat, .material = mirror});
        snapshot.add({.at = {0, 0, 6}, .turn = turn_about({0, 1, 0}, 3.14159265F), .size = {6, 6, 6}, .mesh = mesh, .material = made, .surrounds = true});
        game.picture(snapshot);
        Picture out;
        for (int side = 0; side < 6; ++side) {  // as soon as each side has been drawn anew
            out = game.picture(snapshot);
        }
        game.renderer.forget(mesh), game.renderer.forget(made);
        return out;
    };
    Maps maps = base();
    const Surface same{.red = 0.8F, .green = 0.7F, .blue = 0.6F, .rough = maps.rough, .shines = maps.glows, .metal = maps.metal};
    const int numbers = furthest(seen(sheet(), with(maps)), seen(sheet(), {.surface = same}));
    std::println("in a mirror, numbers: off by {}", numbers);
    CHECK(numbers <= kSame);
    const std::array<float, 6> turned{0.6F, -0.5F, 0.3F, 0.4F, 0.7F, -0.2F};
    for (const Slot& slot : slots()) {
        maps = slot.base(game);
        (maps.*slot.use) = {.picture = slot.keep(game.renderer, slot.points)};
        const Picture straight = seen(sheet(), with(maps)), wanted = seen(laid(sheet(), [&](float u, float v) { return moved_by(turned, u, v); }), with(maps));
        (maps.*slot.use).moved = turned;
        const int moved = furthest(seen(sheet(), with(maps)), wanted);
        std::println("in a mirror, {}: moved off by {}, and what is moved differs by {}", slot.name, moved, furthest(straight, wanted));
        CHECK(moved <= kSame && furthest(straight, wanted) > 2);
    }
    game.light = day(), maps = base();
    // Holes and sides are the same there. What is not seen there looks as if nothing surrounded the mirror.
    const Picture nothing = seen(Shape{}, with(maps)), whole = seen(sheet(), with(maps));
    Maps holed = maps;
    holed.alpha = SurfaceAlpha::cut, holed.colour.picture = game.renderer.keep(of<Image>(wide({2, 1, {{{255, 255, 255, 100}, {255, 255, 255, 160}}}})));
    const Picture half = seen(sheet(), with(holed));  // the left of the wall is on the right of whoever looks away from it, and in the mirror there too
    CHECK(furthest(nothing, whole) > 20 && apart(half, nothing, 0.75F, 0.5F) <= 2 && apart(half, whole, 0.25F, 0.5F) <= 2);
    Shape away = sheet();
    std::swap(away.triangles[1], away.triangles[2]), std::swap(away.triangles[4], away.triangles[5]);
    CHECK(furthest(seen(away, with(maps)), nothing) <= kSame);
    maps.both_sides = true;
    CHECK(furthest(seen(away, with(maps)), nothing) > 20);
}

// HOW MUCH IT MIRRORS. Light of the same strength from everywhere, and no sun: a white thing that gives back all that it gets is not seen before it, and nothing
// is ever brighter.
constexpr float kEven = 0.25F;
std::shared_ptr<const Daylight> even_light() {
    Daylight out = *day();
    out.sun_light = {}, out.haze_metres = 1e9F;
    std::ranges::fill(out.sky_light, Vec3{kEven, kEven, kEven});
    std::ranges::fill(out.sky, std::array<float, 4>{kEven, kEven, kEven, 0});
    out.clear_sky_light = out.clouds_see = {kEven, kEven, kEven};
    soften(out);
    return std::make_shared<const Daylight>(out);
}
SurfaceMaterial lamp_as(const Daylight& by, Vec3 light) { return {.surface = {.red = 0, .green = 0, .blue = 0, .shines = {light.x / by.glowing, light.y / by.glowing, light.z / by.glowing}}}; }

void test_white_ball(Card& card) {
    Game game(card);
    game.light = even_light();
    const Picture all = game.picture(sheet(), lamp_as(*game.light, {kEven, kEven, kEven}));
    const std::uint8_t level = all[3 * (kWide / 2 * kWide + kWide / 2)];
    int most = 0, least = 255;
    for (const float rough : {0.05F, 0.2F, 0.4F, 0.6F, 0.8F, 1.0F}) {
        for (const float metal : {0.0F, 1.0F}) {
            for (const auto& [ior, specular] : {std::pair{1.5F, 1.0F}, {1.0F, 1.0F}, {1.5F, 0.0F}, {2.5F, 1.0F}, {9.0F, 1.0F}}) {
                Maps maps;
                maps.rough = rough, maps.metal = metal, maps.ior = ior, maps.specular = specular;
                const Picture ball_there = game.picture(ball(64), with(maps, {}));
                most = std::max<int>(most, *std::ranges::max_element(ball_there)), least = std::min<int>(least, *std::ranges::min_element(ball_there));
            }
        }
    }
    std::println("a white ball in even light: {} to {}, where that light is {}", least, most, level);
    CHECK(most <= level + 1 && least >= level - 2 && level > 60 && level < 200);
}

// The same sums as view/surface.cpp, which surface_test compares with the exact ones.
void test_mirrors(Card& card) {
    Game game(card);
    Daylight only_sun = *day();
    std::ranges::fill(only_sun.sky_light, Vec3{});
    std::ranges::fill(only_sun.sky, std::array<float, 4>{});
    only_sun.clear_sky_light = only_sun.clouds_see = {}, only_sun.haze_metres = 1e9F;
    soften(only_sun);
    const std::array lights{even_light(), std::make_shared<const Daylight>(only_sun)};
    const Vec3 out{0, 0, 1};
    int most = 0, least = 255;
    for (const auto& light : lights) {
        game.light = light;
        Picture usual;
        for (const float metal : {0.0F, 0.4F, 1.0F}) {
            for (const auto& [ior, specular, colour] : {std::tuple{1.5F, 1.0F, std::array{1.0F, 1.0F, 1.0F}}, {1.0F, 1.0F, {1.0F, 1.0F, 1.0F}}, {2.4F, 1.0F, {1.0F, 1.0F, 1.0F}}, {2.0F, 0.5F, {1.0F, 0.3F, 4.0F}}, {1.5F, 0.0F, {1.0F, 1.0F, 1.0F}}}) {
                Maps maps;
                maps.rough = 0.45F, maps.metal = metal, maps.ior = ior, maps.specular = specular, maps.specular_colour = colour;
                const Surface dark{.red = 0.1F, .green = 0.05F, .blue = 0.02F};
                const Material same{.red = dark.red, .green = dark.green, .blue = dark.blue, .rough = maps.rough, .metal = metal};
                const StraightOn mirrors = straight_on(ior, specular, {colour[0], colour[1], colour[2]});
                const FromAround around = back_from_around(same, 1, mirrors);
                const Vec3 sun = back_from_sun(same, out, out, light->to_sun, mirrors), even = light == lights[0] ? (around.mirrored + around.inside) * kEven : Vec3{};
                const Vec3 sum{even.x + sun.x * light->sun_light.x, even.y + sun.y * light->sun_light.y, even.z + sun.z * light->sun_light.z};
                const Picture seen = game.picture(sheet(), with(maps, dark));
                most = std::max(most, apart(seen, game.picture(sheet(), lamp_as(*light, sum)), 0.5F, 0.5F));
                if (metal == 0) {
                    least = usual.empty() ? least : std::min(least, apart(seen, usual, 0.5F, 0.5F));
                    usual = usual.empty() ? seen : usual;
                }
            }
        }
    }
    std::println("what is mirrored by other numbers: off by {} at most, and from what is usual by {} at least", most, least);
    CHECK(most <= 2 && least > 5);
}

// Glass that is closed all round is a body, whether its back is drawn or not: a look goes into it once and out once. Of an open sheet both sides are the same pane.
void test_closed(Card& card) {
    Game game(card);
    for (const bool closed : {true, false}) {
        Maps maps;
        maps.rough = 0.1F, maps.metal = 0;  // metal would let nothing through
        const Surface glass{.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.8F};
        const Shape shape = closed ? rounded_box({1, 1, 0.01F}, 0.001F, 8) : sheet();
        const Picture one = game.picture(shape, with(maps, glass));
        maps.both_sides = true;
        const int off = apart(one, game.picture(shape, with(maps, glass)), 0.5F, 0.5F);
        std::println("glass {} drawn from both sides instead of one: off by {}", closed ? "closed all round" : "in a sheet", off);
        CHECK(off <= kSame);
    }
}

// The same hull with a hole at its edge, where the eye does not look: that one is no body, and both its sides are always drawn.
Shape with_a_hole(Shape shape) {
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        if (std::ranges::all_of(std::array{0, 1, 2}, [&](std::size_t k) { return shape.corners[shape.triangles[i + k]].at.x < -0.99F; })) {
            shape.triangles.erase(shape.triangles.begin() + static_cast<std::ptrdiff_t>(i), shape.triangles.begin() + static_cast<std::ptrdiff_t>(i) + 3);
            return shape;
        }
    }
    CHECK(false);
    return shape;
}

// What only fades is no glass: of a paper lantern one sees the far inside through the near side. And who stands inside a body of glass sees it from there.
void test_insides(Card& card) {
    Game game(card);
    const Shape hull = rounded_box({1, 1, 0.5F}, 0.001F, 8);
    Maps maps;
    maps.rough = 0.8F, maps.metal = 0, maps.both_sides = true;
    Maps paper = maps;
    paper.alpha = SurfaceAlpha::mixed, paper.opacity = 0.5F;
    const Surface white{.red = 0.8F, .green = 0.7F, .blue = 0.6F}, glass{.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.3F};
    Snapshot nothing;
    nothing.day = game.light;
    const Picture empty = game.picture(nothing, {0, 0, 0.4});
    struct Case {
        const char* what;
        Maps maps;
        Surface surface;
        Place from;
    };
    for (const auto& [what, worn, surface, from] : {Case{"paper from outside", paper, white, {0, 0, 3}}, {"paper from inside", paper, white, {0, 0, 0.4}}, {"glass from inside", maps, glass, {0, 0, 0.4}}}) {
        const Picture seen = game.picture(hull, with(worn, surface), {}, from), holed = game.picture(with_a_hole(hull), with(worn, surface), {}, from);
        const int off = apart(seen, holed, 0.5F, 0.5F);
        std::println("{}: off by {} from the same with a hole in its edge, and by {} from nothing", what, off, apart(seen, empty, 0.5F, 0.5F));
        CHECK(off <= kSame);
    }
}

// A dome whose glass is thick has an outer and an inner wall. Who stands in it is in the air between, not in the glass: each wall counts as one pane, as from outside.
void test_two_walls(Card& card) {
    Game game(card);
    Shape dome = rounded_box({1, 1, 0.5F}, 0.001F, 8);
    const Shape inner = rounded_box({0.98F, 0.98F, 0.48F}, 0.001F, 8);
    const auto first = static_cast<std::uint32_t>(dome.corners.size());
    for (ShapeCorner corner : inner.corners) {
        corner.normal = corner.normal * -1;
        dome.corners.push_back(corner);
    }
    for (std::size_t i = 0; i < inner.triangles.size(); i += 3) {
        dome.triangles.insert(dome.triangles.end(), {first + inner.triangles[i], first + inner.triangles[i + 2], first + inner.triangles[i + 1]});
    }
    Maps one_side;
    one_side.rough = 0.8F, one_side.metal = 0;
    Maps both = one_side;
    both.both_sides = true;
    const Surface glass{.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.5F};
    for (const Place from : {Place{0, 0, 0.4}, {0, 0, 0.9}, {0, 0, 3}}) {
        const int off = apart(game.picture(dome, with(both, glass), {}, from), game.picture(dome, with(one_side, glass), {}, from), 0.5F, 0.5F);
        std::println("glass with two walls from {}: its backs change it by {}", from.z, off);
        CHECK(off <= kSame);
    }
}

// Who is in a single skin of glass that follows bones sees it too.
void test_bent_hull(Card& card) {
    Game game(card);
    Shape hull = rounded_box({1, 1, 0.5F}, 0.001F, 8);
    hull.skin.assign(hull.corners.size(), SkinCorner{.bones = {0, 0, 0, 0}, .shares = {255, 0, 0, 0}});
    Maps maps;
    maps.rough = 0.8F, maps.metal = 0, maps.both_sides = true;
    const Surface glass{.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.3F};
    const std::array<Placement, 1> bones{};
    Instance how;
    how.bones = bones;
    const int off = apart(game.picture(hull, with(maps, glass), how, {0, 0, 0.4}), game.picture(with_a_hole(hull), with(maps, glass), how, {0, 0, 0.4}), 0.5F, 0.5F);
    std::println("glass that bends, from inside: off by {} from the same with a hole in its edge", off);
    CHECK(off <= kSame);
}

// Corners that move apart open a hull, and it is a body no more.
void test_torn(Card& card) {
    Game game(card);
    Maps maps;
    maps.rough = 0.1F, maps.metal = 0, maps.both_sides = true;
    Shape whole;  // each triangle has corners of its own, so that they can part
    const Shape box = rounded_box({1, 1, 0.01F}, 0.001F, 8);
    for (const std::uint32_t corner : box.triangles) {
        whole.triangles.push_back(static_cast<std::uint32_t>(whole.corners.size()));
        whole.corners.push_back(box.corners[corner]);
    }
    Shape torn = whole;
    for (std::size_t i = 0; i < torn.corners.size(); i += 3) {
        if (std::ranges::all_of(std::span(torn.corners).subspan(i, 3), [](const ShapeCorner& corner) { return corner.at.x < -0.99F; })) {
            std::ranges::for_each(std::span(torn.corners).subspan(i, 3), [](ShapeCorner& corner) { corner.at.x -= 0.5F; });  // the end comes off
        }
    }
    const MaterialId made = game.renderer.keep(with(maps, {.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.8F}));
    const MeshId changed = game.renderer.keep(whole), new_one = game.renderer.keep(torn);
    const auto seen = [&](MeshId mesh) {
        Snapshot snapshot;
        snapshot.day = game.light;
        Instance one;
        one.mesh = mesh, one.material = made;
        CHECK(snapshot.add(one));
        return game.picture(snapshot);
    };
    const Picture before = seen(changed);
    game.renderer.change(changed, torn.corners);
    const Picture after = seen(changed), right = seen(new_one);
    std::println("a hull of glass that is torn open: off by {} from one that was made so, and by {} from what it was", apart(after, right, 0.5F, 0.5F), apart(after, before, 0.5F, 0.5F));
    CHECK(apart(after, right, 0.5F, 0.5F) <= kSame && apart(after, before, 0.5F, 0.5F) > kSame);
    game.renderer.change(changed, whole.corners);
    CHECK(apart(seen(changed), before, 0.5F, 0.5F) == 0);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_factors(*card);
    test_meanings(*card);
    test_black(*card);
    test_normals(*card);
    test_from_afar(*card);
    test_places(*card);
    test_edges(*card);
    test_side_by_side(*card);
    test_shade(*card);
    test_corner_colours(*card);
    test_cut(*card);
    test_mixed(*card);
    test_sides(*card, false);
    test_sides(*card, true);
    test_shadows(*card);
    test_other_ways(*card);
    test_in_mirrors(*card);
    test_white_ball(*card);
    test_closed(*card);
    test_insides(*card);
    test_torn(*card);
    test_two_walls(*card);
    test_bent_hull(*card);
    test_mirrors(*card);
}
