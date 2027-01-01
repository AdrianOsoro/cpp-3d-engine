// What a surface is made of point by point, on the graphics card: small pictures of known numbers on a sheet that fills the view, each against a sheet that is
// told the same with one number for all of it, or that has the same picture laid out by its corners. The exposure is that of the day, so it stays.
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/base/rotation.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"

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
        snapshot.day = day();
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
    CardRenderer renderer;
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
struct Slot {
    std::string_view name;
    Use Maps::*use;
    std::function<TextureId(CardRenderer&, const Points&)> keep;
    Points points;  // two by two
};
std::vector<Slot> slots() {
    const auto colours = [](CardRenderer& renderer, const Points& points) { return renderer.keep(of<Image>(points)); };
    const auto shares = [](CardRenderer& renderer, const Points& points) { return renderer.keep(of<NumberImage>(points)); };
    const auto normals = [](CardRenderer& renderer, const Points& points) { return renderer.keep(as_normals(points)); };
    return {{"normals", &Maps::normals, normals, {2, 2, {{{220, 128, 216, 0}, {50, 128, 228, 0}, {128, 215, 220, 0}, {128, 40, 221, 0}}}}},
            {"colour", &Maps::colour, colours, {2, 2, {{{220, 60, 60, 255}, {60, 220, 60, 255}, {60, 60, 220, 255}, {250, 240, 60, 255}}}}},
            {"rough_metal", &Maps::rough_metal, shares, {2, 2, {{{0, 40, 0, 0}, {0, 255, 0, 0}, {0, 90, 255, 0}, {0, 200, 128, 0}}}}},
            {"glow", &Maps::glow, colours, {2, 2, {{{220, 60, 60, 255}, {60, 220, 60, 255}, {60, 60, 220, 255}, {250, 240, 60, 255}}}}}};
}
Maps base() {
    Maps maps;
    maps.rough = 0.8F, maps.metal = 0.9F, maps.glows = {0.8F, 1.2F, 0.4F};
    return maps;
}

void test_places(Card& card) {
    Game game(card);
    const std::array<float, 6> turned{0.6F, -0.5F, 0.3F, 0.4F, 0.7F, -0.2F};
    for (const Slot& slot : slots()) {
        Maps maps = base();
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
        Maps maps = base();
        Use& use = maps.*slot.use;
        const TextureId small = slot.keep(game.renderer, slot.points);
        int most = 0, least = 255;
        for (const PictureEdge across : kAll) {
            for (const PictureEdge down : kAll) {
                use.picture = small, use.across = across, use.down = down;
                const Picture seen = game.picture(laid(sheet(), [](float u, float v) { return std::array{3 * u - 1, 3 * v - 1}; }), with(maps));
                Points all{6, 6, {}};
                for (int i = 0; i < 36; ++i) {
                    all.all.push_back(slot.points.at(beyond(across, i % 6 - 2), beyond(down, i / 6 - 2)));
                }
                use = {.picture = slot.keep(game.renderer, all)};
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
        CHECK(most <= 2 && least > 5);
    }
    // One picture, used twice with different rules in one material and by two materials in one picture of the view.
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
        snapshot.day = day();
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
        (maps.*slot.use) = {.picture = slot.keep(game.renderer, slot.points)};
        const Picture straight = seen(sheet(), with(maps)), wanted = seen(laid(sheet(), [&](float u, float v) { return moved_by(turned, u, v); }), with(maps));
        (maps.*slot.use).moved = turned;
        const int moved = furthest(seen(sheet(), with(maps)), wanted);
        std::println("in a mirror, {}: moved off by {}, and what is moved differs by {}", slot.name, moved, furthest(straight, wanted));
        CHECK(moved <= kSame && furthest(straight, wanted) > 2);
        (maps.*slot.use) = {};
    }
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
    test_other_ways(*card);
    test_in_mirrors(*card);
}
