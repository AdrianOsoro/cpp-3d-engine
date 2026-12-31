// Patterns on the faces of cells: seen near they show, far away they leave the colour as it was, they lie still in the world however far out
// it is, and cells with one are not told apart any more.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/grain.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 320, kHeight = 200;
constexpr std::uint16_t kPlain = 0, kGrained = 1;
using Picture = std::vector<std::uint8_t>;

Mesh floor_of(std::uint16_t material) {  // 32 by 32 cells, one high
    Mesh mesh;
    const auto corner = [&](std::uint32_t x, std::uint32_t z) {
        mesh.vertices.push_back({.place = x | 16U << 10 | z << 20, .look = material | static_cast<std::uint32_t>(index_of(Side::up)) << 16});
    };
    corner(0, 0), corner(0, 512), corner(512, 512), corner(512, 0);
    std::ranges::fill(mesh.starts, 4U);
    mesh.starts[0] = 0;
    return mesh;
}

struct Ground {
    explicit Ground(Card& card) : painter(card, kWidth, kHeight, 1) {
        painter.draw_film(false);  // what is measured here is light, and not how film shows it
        const Material plain{.red = 0.2F, .green = 0.2F, .blue = 0.2F};
        Material grained = plain;
        grained.pattern = 1;
        painter.use_materials(std::array{plain, grained});
        floors = {painter.keep(floor_of(kPlain)), painter.keep(floor_of(kGrained))};
    }
    // From `high` metres above the middle of nine sections, looking down and north.
    Picture look(std::uint16_t material, Place middle, double high) {
        std::vector<DrawItem> items;
        for (const double x : {-48.0, -16.0, 16.0}) {
            for (const double z : {-48.0, -16.0, 16.0}) {
                items.push_back({.mesh = floors[material], .corner = {middle.x + x, middle.y - 1, middle.z + z}});
            }
        }
        painter.draw(Camera::looking({middle.x, middle.y + high, middle.z}, {middle.x, middle.y, middle.z - high * 0.4}, 50, kWidth, kHeight), items);
        return painter.rgb();
    }
    CardPainter painter;
    std::array<MeshHandle, 2> floors;
};

double mean(const Picture& picture) {
    double sum = 0;
    for (const std::uint8_t one : picture) {
        sum += one;
    }
    return sum / static_cast<double>(picture.size());
}
double spread(const Picture& picture) {
    const double middle = mean(picture);
    double sum = 0;
    for (const std::uint8_t one : picture) {
        sum += (one - middle) * (one - middle);
    }
    return std::sqrt(sum / static_cast<double>(picture.size()));
}
int most_apart(const Picture& a, const Picture& b) {
    int most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        most = std::max(most, std::abs(a[i] - b[i]));
    }
    return most;
}

void test_seen_and_not_seen(Ground& ground) {
    const Place here{4000.5, 12, -700.25};
    const Picture none = ground.look(kGrained, here, 3), told_apart = ground.look(kPlain, here, 3);
    CHECK(spread(none) < 1.5 && spread(told_apart) > spread(none) + 0.5);  // without a picture it only takes away what tells cells apart
    ground.painter.use_patterns({.images = {make_grain({.edge = 512, .stones = 128, .uneven = 0.4F, .gaps = 0.4F})}, .reliefs = {}});
    const Picture near = ground.look(kGrained, here, 3), far = ground.look(kGrained, here, 40);
    std::println("spread: near {:.1f}, far {:.1f}, without {:.1f}, cells told apart {:.1f}", spread(near), spread(far), spread(none), spread(told_apart));
    std::println("mean: near {:.1f}, without {:.1f}; far {:.1f}, plain {:.1f}", mean(near), mean(none), mean(far), mean(ground.look(kPlain, here, 40)));
    CHECK(spread(near) > 5 && spread(far) < spread(near) / 2);
    CHECK(std::abs(mean(near) - mean(none)) < 4 && std::abs(mean(far) - mean(ground.look(kPlain, here, 40))) < 2);
    CHECK(ground.look(kPlain, here, 3) == told_apart);  // and nothing of it on what has none
}

// It begins again every 28 metres, so land and eye may move by that and nothing changes: also beyond zero, and 300 km out, where metres in
// floats would have steps of 3 cm.
void test_lies_still(Ground& ground) {
    const Place here{11.5, 12, 5.25};
    const Picture first = ground.look(kGrained, here, 3);
    CHECK(most_apart(first, ground.look(kGrained, here, 3)) == 0);
    for (const double by : {28.0, -28.0, -28.0 * 101, 28.0 * 10715}) {
        const int apart = most_apart(first, ground.look(kGrained, {here.x + by, here.y, here.z - by}, 3));
        std::println("moved by {} metres: at most {} apart", by, apart);
        CHECK(apart <= 2);
    }
    CHECK(most_apart(first, ground.look(kGrained, {here.x + 27, here.y, here.z}, 3)) > 10);
}

// A relief on faces of cells: a level one changes nothing at all, and one that leans towards the sun is brighter than one that leans away from it.
void test_relief(Ground& ground) {
    const Place here{40.5, 12, 7.25};
    const Image half{4, 4, [] {
                         std::vector<std::uint8_t> out(64, 188);
                         for (std::size_t i = 3; i < out.size(); i += 4) {
                             out[i] = 255;
                         }
                         return out;
                     }()};
    const auto with = [&](std::array<std::uint8_t, 4> point) {
        Relief relief{4, 4, {}};
        for (int i = 0; i < 16; ++i) {
            relief.points.insert(relief.points.end(), point.begin(), point.end());
        }
        ground.painter.use_patterns({.images = {half}, .reliefs = {relief}});
        return ground.look(kGrained, here, 3);
    };
    ground.painter.use_patterns({.images = {half}, .reliefs = {}});
    const Picture without = ground.look(kGrained, here, 3);
    CHECK(with({128, 128, 0, 255}) == without);
    // What rises towards east looks west, so the light of a sun in the south-east falls flatter on it.
    ground.painter.use_daylight(daylight_at(unit(Vec3{0.5F, 0.7F, 0.5F})));
    const double x_up = mean(with({178, 128, 0, 255})), x_down = mean(with({78, 128, 0, 255})), z_up = mean(with({128, 178, 0, 255})), z_down = mean(with({128, 78, 0, 255}));
    std::println("relief on a floor: rising to the east {:.1f}, falling {:.1f}; to the south {:.1f}, falling {:.1f}", x_up, x_down, z_up, z_down);
    CHECK(x_down > x_up + 5 && z_down > z_up + 5);
    CHECK(throws<std::invalid_argument>([&] { ground.painter.use_patterns({.images = {half, half}, .reliefs = {Relief{4, 4, std::vector<std::uint8_t>(64, 128)}}}); }));
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    Ground ground(*card);
    test_seen_and_not_seen(ground);
    test_lies_still(ground);
    test_relief(ground);
}
