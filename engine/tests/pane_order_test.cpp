// Looks go out from an eye into a world full of panes, and whatever they pass has to come in the order in which it is drawn, the farthest first.
#include <algorithm>
#include <array>
#include <cmath>
#include <print>
#include <vector>

#include "engine/render/panes.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr int kEdge = 4, kWide = 3;  // cells along a section, sections each way
constexpr float kBall = 0.35F;
using Three = std::array<float, 3>;

Three three(Vec3 v) { return {v.x, v.y, v.z}; }
Vec3 vec(const Three& v) { return {v[0], v[1], v[2]}; }

Pane ball(Vec3 at, float radius, PaneKind kind) { return {.low = at - Vec3{radius, radius, radius}, .high = at + Vec3{radius, radius, radius}, .kind = kind}; }

// How far along the look it is met, or -1.
float met(const Pane& pane, Vec3 look) {
    if (pane.is_thing()) {  // a ball
        const Vec3 middle = (pane.low + pane.high) * 0.5F;
        const float along = dot(middle, look), rest = along * along - dot(middle, middle) + kBall * kBall;
        return rest > 0 && along > 0 ? along - std::sqrt(rest) : -1;
    }
    const Three low = three(pane.low), high = three(pane.high), way = three(look);
    for (std::size_t i = 0; i < 3; ++i) {
        if (low[i] == high[i]) {
            const float far = low[i] / way[i];
            bool within = far > 0;
            for (const std::size_t k : {(i + 1) % 3, (i + 2) % 3}) {
                within = within && far * way[k] > low[k] && far * way[k] < high[k];
            }
            return within ? far : -1;
        }
    }
    return -1;
}

struct World {
    std::vector<std::vector<Pane>> sections;  // from far to near
    std::vector<Pane> surfaces, things;       // the latter from far to near
};

// Glass on the faces of cells, balls in the middle of others: none cuts through another.
World some_world(Dice& dice) {
    const auto part = [&](int whole) { return static_cast<float>(dice.next(static_cast<std::uint32_t>(whole) * 1000)) / 1000; };
    const Vec3 eye{part(kEdge * kWide), part(kEdge * kWide), part(kEdge * kWide)};
    World world;
    std::vector<std::pair<float, std::vector<Pane>>> sections;
    for (int n = 0; n < kWide * kWide * kWide; ++n) {
        const Vec3 corner = Vec3{static_cast<float>(n % kWide), static_cast<float>(n / kWide % kWide), static_cast<float>(n / kWide / kWide)} * kEdge - eye;
        std::vector<Pane> panes;
        for (std::uint32_t i = dice.next(8); i > 0; --i) {
            Three low = three(corner), high = low;
            const std::size_t flat = dice.next(3);
            for (std::size_t k = 0; k < 3; ++k) {
                const std::uint32_t from = dice.next(kEdge);
                low[k] += static_cast<float>(from);
                high[k] = k == flat ? low[k] : low[k] + static_cast<float>(1 + dice.next(kEdge - from));
            }
            if (std::ranges::none_of(panes, [&](const Pane& other) { return std::ranges::all_of(std::array{0, 1, 2}, [&](int k) { const auto j = static_cast<std::size_t>(k); return low[j] <= three(other.high)[j] && high[j] >= three(other.low)[j]; }); })) {
                panes.push_back({.low = vec(low), .high = vec(high)});
            }
        }
        const Vec3 middle = corner + Vec3{1, 1, 1} * (kEdge / 2.0F);
        sections.emplace_back(dot(middle, middle), std::move(panes));
    }
    std::ranges::sort(sections, std::greater{}, [](const auto& one) { return one.first; });
    for (auto& [far, panes] : sections) {
        world.sections.push_back(std::move(panes));
    }
    for (int i = 0; i < 6; ++i) {
        const Vec3 at = Vec3{static_cast<float>(dice.next(kEdge * kWide)) + 0.5F, static_cast<float>(dice.next(kEdge * kWide)) + 0.5F, static_cast<float>(dice.next(kEdge * kWide)) + 0.5F} - eye;
        world.things.push_back(ball(at, kBall, PaneKind::shape));
    }
    std::ranges::sort(world.things, std::greater{}, [](const Pane& one) { return dot(one.low + one.high, one.low + one.high); });
    for (std::uint32_t i = 0; i < world.things.size(); ++i) {
        world.things[i].first = i;
    }
    return world;
}

void test_looks() {
    Dice dice;
    PaneOrder order;
    std::size_t pairs = 0, wrong = 0, worlds_wrong = 0;
    for (int n = 0; n < 300; ++n) {
        World world = some_world(dice);
        order.clear();
        std::uint32_t number = 0;
        for (std::vector<Pane>& panes : world.sections) {
            for (Pane& pane : panes) {
                pane.first = 2 * number++;  // no two follow one another
            }
            PaneOrder::sort_section(panes);
            order.add_section(panes);
        }
        for (const Pane& thing : world.things) {
            order.add_thing(thing);
        }
        const std::vector<Pane> all(order.order().begin(), order.order().end());
        std::vector<Pane> single;
        for (const Pane& pane : all) {  // things that follow one another are one in the order
            for (std::uint32_t i = 0; i < pane.count; ++i) {
                single.push_back(pane.kind == PaneKind::shape ? world.things[pane.first + i] : pane);
            }
        }
        CHECK(single.size() == number + world.things.size());
        const std::size_t before = wrong;
        for (int look = 0; look < 1500; ++look) {
            const Vec3 way = unit({static_cast<float>(dice.next(2000)) - 999.5F, static_cast<float>(dice.next(2000)) - 999.5F, static_cast<float>(dice.next(2000)) - 999.5F});
            float last = 1e9F;
            for (const Pane& pane : single) {
                if (const float at = met(pane, way); at > 0) {
                    ++pairs;
                    wrong += at > last ? 1U : 0U;
                    last = at;
                }
            }
        }
        worlds_wrong += wrong > before ? 1U : 0U;
    }
    std::println("{} panes met by looks, {} of them drawn after a nearer one, in {} of 300 worlds", pairs, wrong, worlds_wrong);
    CHECK(pairs > 100'000);
    CHECK(wrong == 0);
}

// Large panes, for which the distance of the middle says nothing.
void test_large() {
    const Pane wall{.low = {-20, -1, -3}, .high = {2, 3, -3}}, lake{.low = {-50, -2, -400}, .high = {50, -2, 1}, .kind = PaneKind::water_surface};
    const Pane behind = ball({1, 0, -3.5F}, 1, PaneKind::model), before = ball({-15, 0, -2.5F}, 1, PaneKind::shape);  // both reach through the wall with their balls
    CHECK(may_hide(wall, behind) && !may_hide(behind, wall) && may_hide(before, wall) && !may_hide(wall, before));
    CHECK(may_hide(behind, lake) && !may_hide(lake, before));
    PaneOrder order;
    std::vector<Pane> section{wall};
    order.add_section(section);
    order.add_surface(lake);
    order.add_thing(behind);
    order.add_thing(before);
    const std::span<const Pane> all = order.order();
    CHECK(all.size() == 4);
    CHECK(all[0].kind == PaneKind::water_surface && all[1].kind == PaneKind::model && all[2].kind == PaneKind::glass_of_cells && all[3].kind == PaneKind::shape);
}

void test_runs() {
    PaneOrder order;
    for (std::uint32_t i = 0; i < 6; ++i) {
        std::vector<Pane> section{{.low = {-1, -1, -20 + static_cast<float>(i)}, .high = {1, 1, -20 + static_cast<float>(i)}, .block = i / 4, .first = i}};
        order.add_section(section);
    }
    CHECK(order.order().size() == 2 && order.order()[0].count == 4 && order.order()[1].first == 4);
    order.add_thing(ball({0, 0, -18.5F}, 0.2F, PaneKind::model));
    CHECK(order.order().size() == 4 && order.order()[0].count == 2 && order.order()[2].count == 2);
    order.clear();
    CHECK(order.empty() && order.order().empty());
}

}  // namespace

int main() {
    test_runs();
    test_large();
    test_looks();
}
