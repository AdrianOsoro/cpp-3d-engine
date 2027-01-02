// Shapes with simpler levels on the graphics card: far away they cost a part of the triangles, and look as they did; near by, and with CardLook::detail 0, they are as they were made.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <print>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/card/shapes.hpp"
#include "engine/render/levels_of_detail.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/made_car.hpp"
#include "engine/tests/own_requests.hpp"
#include "engine/view/daylight.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77, kWidth = 640, kHeight = 400;
using Picture = std::vector<std::uint8_t>;

const made_car::Car& car() {
    static const made_car::Car made = made_car::car(0.5F);
    return made;
}
const std::vector<ShapeLevels>& levels() {
    static const std::vector<ShapeLevels> made = [] {
        std::vector<PartOfThing> parts;
        for (const made_car::Part& part : car().parts) {
            parts.push_back({.shape = &part.shape, .shine = shine_of({.name = "", .rough = part.surface.rough, .varnish = part.surface.varnish}), .keeps_order = part.surface.clear > 0});
        }
        Jobs jobs;
        return levels_of(parts, &jobs);
    }();
    return made;
}

struct Game {
    explicit Game(Card& card, bool with_levels = true, bool with_bones = false) : renderer(card, 1) {
        for (std::size_t i = 0; i < car().parts.size(); ++i) {
            Shape shape = car().parts[i].shape;
            shape.skin.assign(with_bones ? shape.corners.size() : 0, SkinCorner{.bones = {static_cast<std::uint8_t>(i % 2), 0, 0, 0}, .shares = {255, 0, 0, 0}});
            meshes.push_back(with_levels ? renderer.keep(shape, levels()[i]) : renderer.keep(shape));
            materials.push_back(renderer.keep(SurfaceMaterial{.surface = car().parts[i].surface}));
        }
        ground = renderer.keep(rounded_box({60, 1, 200}, 0.01F, 4)), grey = renderer.keep(SurfaceMaterial{.surface = {.red = 0.2F, .green = 0.2F, .blue = 0.2F, .rough = 0.8F}});
        look.shadows = ShadowQuality::normal;
    }
    Snapshot empty() const {
        Snapshot out;
        out.day = day;
        out.add({.at = {0, -1, 0}, .mesh = ground, .material = grey});
        return out;
    }
    void put(Snapshot& into, Place at, std::uint64_t number, std::uint64_t stays = 0, std::span<const Placement> bones = {}) const {
        for (std::uint32_t part = 0; part < meshes.size(); ++part) {
            into.add({.at = at, .mesh = meshes[part], .material = materials[part], .id = InstanceId{number}, .part = part, .stays = stays, .bones = bones});
        }
    }
    Picture picture(const Snapshot& snapshot, Place eye, Place at) {
        renderer.look(ViewId{}, look);
        if (std::exchange(drawn, true) && pictures > 1) {
            renderer.forget_view(ViewId{});  // or some of the last place is still mixed in
            renderer.look(ViewId{}, look);
        }
        for (int i = 0; i < pictures; ++i) {
            renderer.draw(snapshot, std::array{View{.camera = Camera::looking(eye, at, 50, kWidth, kHeight), .width = kWidth, .height = kHeight}});
        }
        return renderer.rgb(ViewId{});
    }
    const CardNumbers& numbers() const { return renderer.numbers(ViewId{}); }
    CardRenderer renderer;
    std::vector<MeshId> meshes;
    std::vector<MaterialId> materials;
    MeshId ground{};
    MaterialId grey{};
    CardLook look;
    int pictures = 1;  // of the same
    bool drawn = false;
    std::shared_ptr<const Daylight> day = std::make_shared<const Daylight>(daylight_at(unit({0.4F, 0.6F, 0.5F})));
};

void renderer_sees(Game& game, const Snapshot& snapshot, const View& view) {
    game.renderer.look(view.id, game.look);
    game.renderer.draw(snapshot, {&view, 1});
}

// The mean over all that is not as in the picture without cars.
double apart(const Picture& a, const Picture& b, const Picture& none) {
    double sum = 0;
    int many = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]), many += b[i] != none[i] ? 1 : 0;
    }
    return many > 0 ? sum / many : 0;
}

void test_far(Card& card) {
    Game game(card), plain(card, false);
    for (Game* const one : {&game, &plain}) {  // a pixel far away holds many edges: without smoothing the same car is another from place to place
        one->renderer.smooth_over_time(true), one->pictures = 70;
    }
    std::size_t whole = 0;
    for (const made_car::Part& part : car().parts) {
        whole += part.shape.triangles.size() / 3;
    }
    std::size_t before = whole;
    for (const double metres : {0.5, 5.0, 15.0, 40.0, 100.0}) {
        Snapshot snapshot = game.empty(), as_it_was = plain.empty();
        game.put(snapshot, {}, 1), plain.put(as_it_was, {}, 1);
        const Place eye{1 + metres * 0.6, 1.5, 2.2 + metres * 0.8}, at{0, 0.7, 0};
        game.look.detail = 1;
        const Picture simpler = game.picture(snapshot, eye, at);
        const std::size_t triangles = game.numbers().triangles, in_shadow = game.numbers().shadow_triangles;
        const Picture expected = plain.picture(as_it_was, eye, at);
        const std::size_t shadow_before = plain.numbers().shadow_triangles, seen_before = plain.numbers().triangles;
        const Picture none = plain.picture(plain.empty(), eye, at);
        const double off = apart(simpler, expected, none);
        std::println("{} m: {} triangles of {}, {} of {} in the maps of shadows; a number of the car is off by {:.2f} of 255", metres, triangles, seen_before, in_shadow, shadow_before, off);
        CHECK(triangles <= before + whole / 100 && in_shadow < shadow_before && off < (metres < 50 ? 4 : 10));  // at 100 m the whole car is 25 pixels long
        before = triangles;
        game.look.detail = 0;
        const double whole_off = apart(game.picture(snapshot, eye, at), expected, none);
        std::println("    as it was made: off by {:.2f}, {} triangles, {} in shadow maps", whole_off, game.numbers().triangles, game.numbers().shadow_triangles);
        CHECK(whole_off < 0.1 && game.numbers().triangles == seen_before && game.numbers().shadow_triangles == shadow_before);
    }
    CHECK(before * 10 < whole);
}

// Twenty in a row, the far ones first and mixed: each still stands where it stood, whatever their order on the card.
void test_many(Card& card) {
    Game game(card);
    Snapshot snapshot = game.empty();
    constexpr int kMany = 20;
    for (int i = 0; i < kMany; ++i) {
        const int place = i * 7 % kMany;
        game.put(snapshot, {place % 2 == 0 ? -3.0 : 3.0, 0, -6.0 * place}, static_cast<std::uint64_t>(i + 1), 1);
    }
    game.look.detail = 1;
    const Picture simpler = game.picture(snapshot, {0, 2, 8}, {0, 0, -30});
    const std::size_t triangles = game.numbers().triangles, calls = game.numbers().calls;
    game.look.detail = 0;
    const Picture expected = game.picture(snapshot, {0, 2, 8}, {0, 0, -30});
    const std::size_t whole = game.numbers().triangles, calls_whole = game.numbers().calls;
    const double off = apart(simpler, expected, game.picture(game.empty(), {0, 2, 8}, {0, 0, -30}));
    std::println("{} cars: {} triangles instead of {}; a number of them is off by {:.2f} of 255", kMany, triangles, whole, off);
    CHECK(triangles * 3 < whole && off < 4 && calls > calls_whole);  // each level of each part is a call of its own
    game.look.detail = 1, game.look.show_levels = true;
    CHECK(game.picture(snapshot, {0, 2, 8}, {0, 0, -30}) != simpler && game.numbers().triangles == triangles);
    game.look.show_levels = false;
    CHECK(game.picture(snapshot, {0, 2, 8}, {0, 0, -30}) == simpler);
}

// A car that drives away changes level a few times, and one that trembles does not.
void test_steady(Card& card, bool smooth) {
    Game game(card);
    game.renderer.smooth_over_time(smooth);
    std::size_t last = 0;
    const auto changes = [&](const auto& metres_at, int pictures) {
        int out = 0;
        for (int i = 0; i < pictures; ++i) {
            Snapshot snapshot = game.empty();
            game.put(snapshot, {0, 0, -metres_at(i)}, 1);
            game.picture(snapshot, {0, 1.5, 0}, {0, 1, -20});
            out += game.numbers().triangles != last ? 1 : 0;
            last = game.numbers().triangles;
        }
        return out;
    };
    const int away = changes([](int i) { return 5 + 0.3 * i; }, 300);
    CHECK(away > 3 && away <= 2 + static_cast<int>(levels()[0].levels.size()));
    int trembling = 0;
    for (double metres = 10; metres < 60; metres *= 1.07) {
        static_cast<void>(changes([&](int) { return metres; }, 1));
        trembling = std::max(trembling, changes([&](int i) { return metres * (1 + 0.05 * std::sin(i * 2.0)); }, 30));
    }
    std::println("{}: driving away: {} changes of level; trembling: {} at most", smooth ? "smoothed over time" : "each picture by itself", away, trembling);
    CHECK(trembling <= 2);
}

// Nothing moves and the picture is smoothed over time: it still shows what is asked of it from then on.
void test_at_rest(Card& card) {
    constexpr int kSettled = 70;
    Game game(card);
    game.renderer.smooth_over_time(true), game.pictures = 1;
    Snapshot snapshot = game.empty();
    game.put(snapshot, {}, 1);
    const auto after = [&](int pictures) {
        Picture out;
        for (int i = 0; i < pictures; ++i) {
            out = game.picture(snapshot, {9, 1.5, 12}, {0, 0.7, 0});
        }
        return out;
    };
    const auto most = [](const Picture& a, const Picture& b) {
        int out = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            out = std::max(out, std::abs(a[i] - b[i]));
        }
        return out;
    };
    game.look.detail = 0;
    const Picture whole = after(kSettled);
    game.look.show_levels = true;
    const Picture coloured = after(kSettled);
    game.look.show_levels = false, game.look.detail = 20;
    const Picture coarse = after(kSettled);
    game.look.detail = 0;
    const Picture again = after(kSettled);
    std::println("at rest: colours for the levels change a number by {}, a coarse level by {}, and back again leaves {}", most(whole, coloured), most(whole, coarse), most(whole, again));
    CHECK(most(whole, coloured) > 60 && most(whole, coarse) > 30 && 4 * most(whole, again) < most(whole, coarse));  // a little of what was before stays mixed in
}

Placement moved(Vec3 by, float size = 1) {
    Placement out;
    out.m = {size, 0, 0, by.x, 0, size, 0, by.y, 0, 0, size, by.z};
    return out;
}

// What counts is where its bones have brought it and how large they have made it, not where it was modelled: as the same car that was put there.
void test_bending(Card& card) {
    Game stiff(card), bent(card, true, true);
    struct Case {
        const char* what;
        Place at;
        Vec3 by;
        float size;
        bool all = true;  // or only what follows the first bone, every other part
    };
    for (const Case& one : {Case{"a bone brings it near", {0, 0, -40}, {0, 0, 33}, 1}, Case{"a bone takes it away", {0, 0, -7}, {0, 0, -33}, 1}, Case{"a bone makes it large", {0, 0, -60}, {}, 5}, Case{"one of two bones brings its parts near", {0, 0, -40}, {0, 0, 33}, 1, false}}) {
        std::array<std::size_t, 2> seen{}, in_shadow{};
        for (const bool bends : {false, true}) {
            Game& game = bends ? bent : stiff;
            Snapshot snapshot = game.empty();
            const std::array bones{moved(one.by, one.size), one.all ? moved(one.by, one.size) : Placement{}};
            if (bends) {
                game.put(snapshot, one.at, 1, 0, bones);
            } else {
                for (std::uint32_t part = 0; part < game.meshes.size(); ++part) {
                    snapshot.add({.at = one.at + one.by, .size = {one.size, one.size, one.size}, .mesh = game.meshes[part], .material = game.materials[part], .id = InstanceId{1}, .part = part});
                }
            }
            game.picture(snapshot, {0, 1.5, 0}, {0, 1, -20});
            seen[bends ? 1 : 0] = game.numbers().triangles, in_shadow[bends ? 1 : 0] = game.numbers().shadow_triangles;
        }
        std::println("{}: {} triangles, and {} of a stiff one there; in maps of shadows {} and {}", one.what, seen[1], seen[0], in_shadow[1], in_shadow[0]);
        CHECK(seen[1] == seen[0]);  // all parts have the level of the nearest, or a gap would open between two of them
        CHECK(!one.all || (in_shadow[1] >= in_shadow[0] && in_shadow[1] <= 2 * in_shadow[0]));  // where half of it stays behind, that half lies in other maps
    }
}

// Beside the middle of a wide picture the same metres are more pixels.
void test_wide(Card& card) {
    Game game(card);
    game.renderer.smooth_over_time(false);
    std::vector<std::size_t> of_level{0};
    for (const made_car::Part& part : car().parts) {
        of_level[0] += part.shape.triangles.size() / 3;
    }
    for (std::size_t i = 0; i < levels()[0].levels.size(); ++i) {
        of_level.push_back(0);
        for (const ShapeLevels& part : levels()) {
            of_level.back() += part.levels[i].count / 3;
        }
    }
    Game none(card);
    const Camera camera = Camera::looking({0, 1, 0}, {0, 1, -10}, 90, kWidth, kHeight);
    const View view{.camera = camera, .width = kWidth, .height = kHeight};
    renderer_sees(none, none.empty(), view);
    const std::size_t alone = none.numbers().triangles;
    double worst = 0;
    int away = 0;
    for (float metres = 8; metres < 90; metres *= 1.13F) {
        for (const float aside : {0.0F, 0.5F, 0.85F, 0.97F}) {
            const Place at{static_cast<double>(aside * camera.half_width * metres), static_cast<double>(1 + aside * camera.half_height * metres), static_cast<double>(-metres)};
            Snapshot snapshot = game.empty();
            game.put(snapshot, at, 1);
            renderer_sees(game, snapshot, view);
            const auto level = static_cast<std::size_t>(std::ranges::find(of_level, game.numbers().triangles - alone) - of_level.begin());
            CHECK(level < of_level.size());
            if (level == 0) {
                continue;
            }
            ++away;
            const ShapeLevels& box = levels()[0];
            for (int i = 0; i < 8; ++i) {  // as many pixels as the error is there, along the line from the middle of the picture
                const Vec3 corner = box.middle + Vec3{i % 2 == 0 ? -box.half.x : box.half.x, i / 2 % 2 == 0 ? -box.half.y : box.half.y, i / 4 == 0 ? -box.half.z : box.half.z};
                const Vec3 way{static_cast<float>(at.x) + corner.x, static_cast<float>(at.y) - 1 + corner.y, static_cast<float>(at.z) + corner.z};
                const float ahead = -way.z, right = way.x / ahead, up = way.y / ahead;
                if (std::abs(right) < camera.half_width && std::abs(up) < camera.half_height) {
                    const float metres_each = 2 * camera.half_height / kHeight;
                    worst = std::max(worst, static_cast<double>(box.levels[level - 1].seen * std::sqrt(1 + right * right + up * up) / ahead / metres_each));
                }
            }
        }
    }
    std::println("in a picture 90 degrees high: a level is off by {:.2f} pixels at most, {} were looked at", worst, away);
    CHECK(away > 20 && worst <= static_cast<double>(game.look.detail) * 1.001);
}

// The maps of a lamp look in six directions, each 90 degrees wide: towards the corners of such a field the same metres are more texels, three times as many at the most.
void test_of_a_lamp() {
    constexpr float kTexel = 2.0F / 340;
    Dice dice;
    const auto one = [&] { return static_cast<float>(dice.next(2'001)) / 1'000 - 1; };
    const auto across = [](Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
    double worst = 0, least_strict = 0;
    for (int i = 0; i < 20'000; ++i) {
        const Vec3 lamp{one() * 5, one() * 5, one() * 5}, x = unit({one(), one(), 1.5F}), y = unit(across(x, {0, 1, 0.1F})), z = across(x, y);
        const float away = 1 + 9 * std::abs(one());
        const ShapesInView::Whole whole{.middle = lamp + unit({one(), one(), one() + 0.001F}) * away, .ways = {x, y, z}, .half = Vec3{1 + one(), 1 + one(), 1 + one()} * 0.4F};
        const float may = ShapesInView::allowed_of_lamp(lamp, kTexel)(whole);
        double here = 0;
        for (int k = 0; k < 20; ++k) {
            const Vec3 way = whole.middle + x * (whole.half.x * one()) + y * (whole.half.y * one()) + z * (whole.half.z * one()) - lamp;
            const float ahead = std::max({std::abs(way.x), std::abs(way.y), std::abs(way.z)}), far = std::sqrt(dot(way, way));
            if (far > 0.01F) {  // so many texels is it off there, along the line from the middle of the field
                here = std::max(here, static_cast<double>(may * (far / ahead) * (far / ahead) / far / kTexel));
            }
        }
        worst = std::max(worst, here), least_strict += here;
    }
    std::println("in the maps of a lamp: off by {:.2f} texels at most, {:.2f} on average where a thing is nearest", worst, least_strict / 20'000);
    CHECK(worst <= 0.5001 && least_strict / 20'000 > 0.3);
}

// Cars that drive, one that bends, bodies of glass with both sides, one of them round the eye, a lamp and the sun, both with shadows: once the lists have grown nobody asks the heap for memory.
void test_heap(Card& card, bool smooth) {
    Game game(card), bent(card, true, true);
    for (const Game* const one : {&game, &bent}) {
        Snapshot snapshot = one->empty();
        CardRenderer& renderer = const_cast<Game*>(one)->renderer;
        renderer.smooth_over_time(smooth), renderer.look(ViewId{}, one->look);
        const MeshId hull = renderer.keep(rounded_box({1, 1, 1}, 0.01F, 4));
        SurfaceMaterial glass{.surface = {.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.8F}};
        glass.maps.emplace();
        glass.maps->rough = 0.3F, glass.maps->metal = 0, glass.maps->both_sides = true;
        const MaterialId pane = renderer.keep(glass);
        heap::Record record;
        record.pause();
        for (int i = 0; i < 60; ++i) {
            snapshot.clear();
            snapshot.day = one->day;
            snapshot.add({.at = {0, -1, 0}, .mesh = one->ground, .material = one->grey});
            CHECK(snapshot.add(Lamp{.at = {0, 4, -12}, .light = {20, 20, 20}, .reach = 20, .shadows = true}));
            const std::array bones{moved({0, 0, static_cast<float>(i) * 0.1F}), moved({0, 0, static_cast<float>(i) * 0.1F})};
            for (int k = 0; k < 8; ++k) {  // in no order, so that each list has to be sorted
                one->put(snapshot, {k % 2 == 0 ? -3.0 : 3.0, 0, -4.0 - 7 * (k * 3 % 8) + 0.02 * i}, static_cast<std::uint64_t>(k + 1), 0, one == &bent ? std::span<const Placement>(bones) : std::span<const Placement>());
            }
            for (int k = 0; k < 12; ++k) {
                snapshot.add({.at = {0, 2, 8 - 4.0 * (k * 5 % 12)}, .mesh = hull, .material = pane, .id = InstanceId{100U + static_cast<std::uint64_t>(k)}});
            }
            const View view{.camera = Camera::looking({0, 2, 8}, {0, 0, -30}, 50, kWidth, kHeight), .width = kWidth, .height = kHeight};
            if (i >= 20) {
                record.go_on();
            }
            renderer.draw(snapshot, {&view, 1});
            record.pause();
            renderer.rgb(ViewId{});  // waits for the card, as a game does
        }
        const std::uint64_t asked = own_requests(record);
        std::println("{} requests to the heap in 40 pictures of cars{}; {} triangles in the maps of the sun and a lamp", asked, one == &bent ? " that bend" : "", one->numbers().shadow_triangles);
        CHECK(one->numbers().shadow_triangles > 0 && one->numbers().lamp_shadow_maps == 1 && asked == 0);
    }
}

// Once its corners are changed, nobody knows how far the simpler ones are off.
void test_changed(Card& card) {
    Game game(card);
    Snapshot snapshot = game.empty();
    game.put(snapshot, {}, 1);
    const Place eye{30, 2, 40};
    game.picture(snapshot, eye, {});
    const std::size_t before = game.numbers().triangles;
    game.renderer.change(game.meshes[0], car().parts[0].shape.corners);
    game.picture(snapshot, eye, {});
    CHECK(game.numbers().triangles > before + car().parts[0].shape.triangles.size() / 3 / 2);
}

// A closed body of glass leaves out its back, an open one does not, and a level may be open where the shape is closed or the other way round: what is drawn decides. And things change places on the
// card, by their levels: whether the eye is in one is asked of that one.
void test_glass(Card& card) {
    const Shape closed = rounded_box({1, 1, 1}, 0.001F, 8);
    Shape open = closed;
    for (std::size_t i = 0; i < open.triangles.size() && open.triangles.size() == closed.triangles.size(); i += 3) {
        if (std::ranges::all_of(std::span(open.triangles).subspan(i, 3), [&](std::uint32_t corner) { return open.corners[corner].at.x < -0.99F; })) {
            open.triangles.erase(open.triangles.begin() + static_cast<std::ptrdiff_t>(i), open.triangles.begin() + static_cast<std::ptrdiff_t>(i) + 3);
        }
    }
    CHECK(is_closed(closed.corners, closed.triangles) && !is_closed(open.corners, open.triangles));
    const auto with_level = [](const Shape& level) {
        return ShapeLevels{.triangles = level.triangles, .levels = {{.first = 0, .count = static_cast<std::uint32_t>(level.triangles.size()), .error = 1e-4F, .seen = 1e-4F}}, .middle = {}, .half = {1, 1, 1}};
    };
    Game game(card);
    CardRenderer& renderer = game.renderer;
    SurfaceMaterial glass{.surface = {.red = 0.3F, .green = 0.6F, .blue = 0.4F, .clear = 0.5F}};
    glass.maps.emplace();
    glass.maps->rough = 0.3F, glass.maps->metal = 0, glass.maps->both_sides = true;
    const MaterialId made = renderer.keep(glass);
    const auto most = [](const Picture& a, const Picture& b) {
        int out = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            out = std::max(out, std::abs(a[i] - b[i]));
        }
        return out;
    };
    const auto far = [&](MeshId mesh) {
        Snapshot snapshot = game.empty();
        snapshot.add({.at = {0, 1, -12}, .mesh = mesh, .material = made, .id = InstanceId{1}});
        return game.picture(snapshot, {0, 1, 0}, {0, 1, -12});
    };
    const MeshId closed_open = renderer.keep(closed, with_level(open)), open_closed = renderer.keep(open, with_level(closed));
    const Picture as_closed = far(renderer.keep(closed)), as_open = far(renderer.keep(open));
    const int opens = most(far(closed_open), as_open), closes = most(far(open_closed), as_closed), between = most(as_closed, as_open);
    std::println("glass far away, closed with an open level: off by {} from an open one; open with a closed level: off by {} from a closed one; these two are {} apart", opens, closes, between);
    CHECK(opens <= 1 && closes <= 1 && between > 3);

    // Two of one shape, whose level has the same triangles. Without levels they lie on the card as they came; with them the far one goes behind the near one.
    const MeshId hull = renderer.keep(closed, with_level(closed)), without = renderer.keep(closed);
    const auto from_within = [&](MeshId mesh, bool near_too) {
        Snapshot snapshot = game.empty();
        snapshot.add({.at = {0, 1.5, -14}, .mesh = mesh, .material = made, .id = InstanceId{1}});
        if (near_too) {
            snapshot.add({.at = {0, 1.5, 0}, .mesh = mesh, .material = made, .id = InstanceId{2}});
        }
        return game.picture(snapshot, {0, 1.5, 0.3}, {0, 1.5, -14});
    };
    const Picture with_levels = from_within(hull, true);
    const int off = most(with_levels, from_within(without, true)), seen = most(with_levels, from_within(hull, false));
    std::println("from within a hull of glass at one far away: off by {} from the same without levels, and by {} if there is no hull round the eye", off, seen);
    CHECK(off <= 1 && seen > 3);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (card == nullptr) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_far(*card);
    test_many(*card);
    test_steady(*card, true), test_steady(*card, false);
    test_at_rest(*card);
    test_bending(*card);
    test_wide(*card);
    test_changed(*card);
    test_glass(*card);
    test_of_a_lamp();
    test_heap(*card, false), test_heap(*card, true);
    std::println("levels of detail on the card: all good");
}
