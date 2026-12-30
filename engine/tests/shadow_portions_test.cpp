// A wide shadow map is too much work for the time of one picture, so it is drawn in portions. Seen from outside: no picture gets more than
// a portion, none ever shows a map that is half ready, and in the end the shadows are those of a painter that drew everything at once.
// Also when land is replaced or the eye flies away in the middle of it.
#include <algorithm>
#include <cmath>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/waves.hpp"
#include "engine/view/sun_view.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 320, kHeight = 200;
constexpr int kAcross = 40;  // so many pieces of land each way, of 32 m
constexpr double kMiddle = kAcross * 16;

using Picture = std::vector<std::uint8_t>;

// A wide floor, and roofs that hang over a part of it.
struct Land {
    Land(Card& card) : painter(card, kWidth, kHeight, 1) {
        painter.use_materials(kMaterials);
        piece = painter.keep(a_mesh(32));
        for (int i = 0; i < kAcross * kAcross; ++i) {
            floor.push_back({piece, {i % kAcross * 32.0, 0, i / kAcross * 32.0}});
        }
        put_roofs(0, piece);
        painter.draw_shadows(ShadowQuality::normal);
    }
    // Four rows of them. `moved` metres to the side of where they are at first.
    void put_roofs(double moved, MeshHandle mesh) {
        casters = floor;
        for (int i = 0; i < 4 * kAcross; ++i) {
            casters.push_back({mesh, {i % kAcross * 32.0, 40, (i / kAcross * 8 + 5) * 32.0 + moved}});
        }
    }
    void draw(double x) {
        painter.throw_shadows(casters, casters);
        painter.draw(Camera::looking({x, 300, kMiddle - 250}, {x, 0, kMiddle}, 80, kWidth, kHeight), floor);
    }
    Picture picture(double x) {
        draw(x);
        return painter.rgb();
    }
    CardPainter painter;
    MeshHandle piece{};
    std::vector<DrawItem> floor, casters;
};

Picture at_once(Card& card, double moved, double x) {
    Land land(card);
    land.put_roofs(moved, land.piece);
    const Picture out = land.picture(x);
    CHECK(land.painter.numbers().shadow_maps == 4);
    return out;
}

int different(const Picture& a, const Picture& b) {
    int out = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        out += std::abs(a[i] - b[i]) > 1 ? 1 : 0;
    }
    return out;
}

// Neither lighter nor darker than both. A map that is only half drawn would let light through where both have shadow.
bool between(const Picture& a, const Picture& now, const Picture& b) {
    for (std::size_t i = 0; i < now.size(); ++i) {
        if (now[i] + 2 < std::min(a[i], b[i]) || now[i] > std::max(a[i], b[i]) + 2) {
            return false;
        }
    }
    return true;
}

void test_roofs_move(Card& card) {
    const Picture before = at_once(card, 0, kMiddle), after = at_once(card, 64, kMiddle);
    CHECK(different(before, after) > kWidth * kHeight / 20);
    Land land(card);
    CHECK(land.picture(kMiddle) == before);
    const std::size_t all = land.painter.numbers().shadow_triangles;
    land.put_roofs(64, land.piece);
    std::size_t maps = 0, most = 0;
    int busy = 0;
    for (int i = 0; i < 100; ++i) {
        const Picture now = land.picture(kMiddle);
        CHECK(between(before, now, after));
        maps += land.painter.numbers().shadow_maps;
        most = std::max(most, land.painter.numbers().shadow_triangles);
        busy += land.painter.numbers().shadow_triangles > 0 ? 1 : 0;
    }
    std::println("four maps have {} triangles; {} drawn anew in {} pictures, with {} at most", all, maps, busy, most);
    CHECK(maps >= 2);  // those that the roofs reach into
    CHECK(most <= std::ranges::max(kPortion) * 11 / 10 && all > 4 * std::ranges::max(kPortion));
    CHECK(land.picture(kMiddle) == after && land.painter.numbers().shadow_triangles == 0);
}

// The roofs' mesh is given back while a map is being drawn, and another one takes its place.
void test_land_is_replaced(Card& card) {
    const Picture after = at_once(card, 64, kMiddle);
    for (const int pause : {1, 3, 6, 9}) {
        Land land(card);
        const MeshHandle first = land.painter.keep(a_mesh(32));
        land.put_roofs(64, first);
        land.draw(kMiddle);
        land.put_roofs(0, first);
        for (int i = 0; i < pause; ++i) {
            land.draw(kMiddle);
        }
        land.painter.forget(first);
        land.put_roofs(64, land.painter.keep(a_mesh(32)));
        for (int i = 0; i < 120; ++i) {
            land.draw(kMiddle);
        }
        CHECK(land.picture(kMiddle) == after && land.painter.numbers().shadow_triangles == 0);
    }
}

// The eye flies on, slowly and then so far that no map can wait. The shadows are right in each picture.
void test_the_eye_moves(Card& card) {
    Land land(card);
    land.draw(kMiddle);
    double x = kMiddle;
    int in_portions = 0;
    for (const double step : {2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 2.0, 30.0, 2.0, 2.0, 60.0, 2.0, 150.0, 2.0}) {
        x += step;
        const Picture now = land.picture(x);
        in_portions += land.painter.numbers().shadow_triangles > 0 && land.painter.numbers().shadow_maps == 0 ? 1 : 0;
        CHECK(different(now, at_once(card, 0, x)) < kWidth * kHeight / 200);
    }
    CHECK(in_portions > 0);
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
    test_roofs_move(*card);
    test_land_is_replaced(*card);
    test_the_eye_moves(*card);
}
