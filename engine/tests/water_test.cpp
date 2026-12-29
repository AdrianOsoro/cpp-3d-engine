// Water and window glass as the graphics card draws them. Nothing appears on the desktop.
#include <algorithm>
#include <cmath>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/voxel/mesh.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
using Picture = std::vector<std::uint8_t>;

// A lake of 512 metres, its surface at the height 0 and its bed 3 metres below, each made of one section of large cells. The water
// `hides` all beneath it as far away, or is see-through as near.
struct Lake {
    CardPainter painter;
    std::vector<DrawItem> items;
    Lake(Card& card, Mirrors mirrors, bool hides, float opacity = 0.93F) : painter(card, kWidth, kHeight, 1) {
        painter.use_materials(std::vector<Material>{{}, {0.05F, 0.11F, 0.12F, opacity, false, mirrors}, {0.25F, 0.2F, 0.15F}});
        std::vector<Look> looks(3);
        looks[0].empty = true;
        looks[1].material.fill(1);
        looks[1].layer = hides ? Layer::solid : Layer::see_through;
        looks[2].material.fill(2);
        looks[2].body = 1;
        const Cells air{};
        const Borders open = Borders::of(PackedSection::pack(air), air);
        constexpr float kCell = 16;
        const auto add = [&](CellId id, float top) {
            Cells all;
            all.fill(id);
            items.push_back({painter.keep(Mesher().build(LookTable(looks), all, {&open, &open, &open, &open, &open, &open})), {-256, top - kCell * kSectionEdge, -256}, kCell, 0});
        };
        add(1, 0);
        add(2, -3);
    }
    Picture seen(Vec3 towards, float height = 4) {
        painter.draw(Camera::looking({0, height, 0}, {towards.x, height + towards.y, towards.z}, 40, kWidth, kHeight), items);
        return painter.rgb();
    }
};

// Of the 40 rows in the middle, so that the horizon stays out of it.
Vec3 mean(const Picture& picture) {
    constexpr std::size_t kFrom = (kHeight / 2 - 20) * kWidth * 3, kTo = (kHeight / 2 + 20) * kWidth * 3;
    Vec3 sum;
    for (std::size_t i = kFrom; i < kTo; i += 3) {
        sum = sum + Vec3{static_cast<float>(picture[i]), static_cast<float>(picture[i + 1]), static_cast<float>(picture[i + 2])};
    }
    return sum * (3 / static_cast<float>(kTo - kFrom));
}
float apart(Vec3 a, Vec3 b) { return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)}); }

// From above one sees into the water, at a flat angle the sky in it.
void test_flat_angles_mirror(Card& card) {
    for (const Mirrors kind : {Mirrors::like_water, Mirrors::like_a_pane}) {
        Lake lake(card, kind, true);
        const Vec3 away = unit({-afternoon().to_sun.x, 0, -afternoon().to_sun.z});  // the sun is behind us and does not glitter
        float before = 0;
        for (const float down : {4.0F, 0.4F, 0.15F}) {
            const Vec3 colour = mean(lake.seen({away.x, -down, away.z}));
            const float light = colour.x + colour.y + colour.z;
            std::println("looking down {:.2f} for each metre ahead: {:.0f} {:.0f} {:.0f}", down, colour.x, colour.y, colour.z);
            CHECK(light > before + 10);
            before = light;
        }
    }
}

// Near water is drawn as see-through, far water as if it hid all: at the border of the two nobody may see a difference.
void test_same_near_and_far(Card& card) {
    Lake near(card, Mirrors::like_water, false), far(card, Mirrors::like_water, true);
    for (const Vec3 towards : {Vec3{0.3F, -0.4F, 1}, Vec3{-1, -0.35F, 0.2F}}) {
        const float difference = apart(mean(near.seen(towards)), mean(far.seen(towards)));
        std::println("near and far water differ by {:.1f} of 255", difference);
        CHECK(difference < 8);
    }
}

// The sun glitters on the side where it stands.
void test_glitter(Card& card) {
    Lake lake(card, Mirrors::like_water, true);
    const Vec3 sun = afternoon().to_sun;
    const auto brightest = [&](Vec3 towards) { return std::ranges::max(lake.seen(towards)); };
    const Vec3 to = mean(lake.seen({sun.x, -sun.y, sun.z})), from = mean(lake.seen({-sun.x, -sun.y, -sun.z}));
    CHECK(to.x > from.x + 5);
    CHECK(brightest({sun.x, -sun.y, sun.z}) >= 245);
}

// Water moves only with the time it is given, and comes round without a jump.
void test_time(Card& card) {
    Lake lake(card, Mirrors::like_water, true);
    const Vec3 towards{0.3F, -0.5F, 1};
    const Picture still = lake.seen(towards);
    CHECK(lake.seen(towards) == still);
    lake.painter.move_waves_to(3);
    const Picture later = lake.seen(towards);
    CHECK(later != still && apart(mean(later), mean(still)) < 4);
    const auto step = [&](double from, double to) {
        lake.painter.move_waves_to(from);
        const Picture a = lake.seen(towards);
        lake.painter.move_waves_to(to);
        const Picture b = lake.seen(towards);
        double sum = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            sum += std::abs(a[i] - b[i]);
        }
        return sum / static_cast<double>(a.size());
    };
    const double usual = step(500, 500.016), round = step(999.992, 1000.008), long_after = step(100000, 100000.016);
    std::println("from one frame to the next water changes by {:.2f}, {:.2f} where the waves come round", usual, round);
    CHECK(round < 1.5 * usual + 0.1 && long_after < 1.5 * usual + 0.1);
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
    test_flat_angles_mirror(*card);
    test_same_near_and_far(*card);
    test_glitter(*card);
    test_time(*card);
    std::println("water and glass: all as they should be");
}
