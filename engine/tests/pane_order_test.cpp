// Looks go out from an eye into a world full of panes, and whatever they pass has to come in the order in which it is drawn, the farthest first.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iterator>
#include <print>
#include <vector>

#include "engine/base/rotation.hpp"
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

// The box that fits into a ball: what lies in it lies in the ball too.
Placement box_of(const Pane& ball) { return into_box({}, ball.low * 0.79F + ball.high * 0.21F, ball.low * 0.21F + ball.high * 0.79F); }

// How far along the look it is met, or -1.
float met(const Pane& pane, Vec3 look) {
    if (pane.is_thing()) {  // a ball, of which only what looks to the eye is drawn; or its far side, if the eye is in it
        const Vec3 middle = (pane.low + pane.high) * 0.5F;
        const float radius = (pane.high.x - pane.low.x) * 0.5F, along = dot(middle, look), rest = along * along - dot(middle, middle) + radius * radius;
        const bool within = dot(middle, middle) < radius * radius;
        return rest > 0 && (within || along > 0) ? along + (within ? std::sqrt(rest) : -std::sqrt(rest)) : -1;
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
    std::size_t round_the_eye = 0;            // of them
};

// Glass on the faces of cells, balls in the middle of others: none cuts through another.
World some_world(Dice& dice) {
    const auto part = [&](int whole) { return static_cast<float>(dice.next(static_cast<std::uint32_t>(whole) * 1000)) / 1000; };
    const Vec3 eye{part(kEdge * kWide), part(kEdge * kWide), part(kEdge * kWide)};
    const bool thin = dice.next(2) == 0;  // then there is room for water
    World world;
    std::vector<std::pair<float, std::vector<Pane>>> sections;
    for (int n = 0; n < kWide * kWide * kWide; ++n) {
        const Vec3 corner = Vec3{static_cast<float>(n % kWide), static_cast<float>(n / kWide % kWide), static_cast<float>(n / kWide / kWide)} * kEdge - eye;
        std::vector<Pane> panes;
        for (std::uint32_t i = dice.next(thin ? 2 : 8); i > 0; --i) {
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
    // Water, still or upright, over many sections, where it cuts through none of them.
    for (int tries = 0; tries < 40 && world.surfaces.size() < 3; ++tries) {
        Three low{}, high{};
        const std::size_t flat = dice.next(3);
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t from = dice.next(kEdge * kWide - 2);
            low[k] = static_cast<float>(from) + (k == flat ? 0.05F : 0) - three(eye)[k];
            high[k] = k == flat ? low[k] : low[k] + static_cast<float>(2 + dice.next(static_cast<std::uint32_t>(kEdge * kWide) - from - 1));
        }
        const auto cuts = [&](const Pane& other) { return std::ranges::all_of(std::array<std::size_t, 3>{0, 1, 2}, [&](std::size_t k) { return low[k] <= three(other.high)[k] && high[k] >= three(other.low)[k]; }); };
        if (std::ranges::none_of(world.surfaces, cuts) && std::ranges::none_of(world.sections, [&](const std::vector<Pane>& panes) { return std::ranges::any_of(panes, cuts); })) {
            world.surfaces.push_back({.low = vec(low), .high = vec(high), .kind = PaneKind::water_surface, .first = static_cast<std::uint32_t>(2 * world.surfaces.size())});
        }
    }
    for (int i = 0; i < 6; ++i) {
        const Vec3 at = Vec3{static_cast<float>(dice.next(kEdge * kWide)) + 0.5F, static_cast<float>(dice.next(kEdge * kWide)) + 0.5F, static_cast<float>(dice.next(kEdge * kWide)) + 0.5F} - eye;
        world.things.push_back(ball(at, kBall, PaneKind::shape));
    }
    // Liquid in some of them, off their middles. And glass all round the eye, now and then with some of the others in it, where it cuts through nothing.
    for (std::size_t i = 0; i < 3; ++i) {
        const Vec3 off = Vec3{part(1) - 0.5F, part(1) - 0.5F, part(1) - 0.5F} * 0.25F;
        world.things.push_back(ball((world.things[i].low + world.things[i].high) * 0.5F + off, 0.1F, PaneKind::shape));
    }
    for (int tries = 0, found = 0; tries < 40 && found < 2; ++tries) {
        const float radius = 0.3F + 4 * part(1);
        const Pane round = ball(Vec3{part(1) - 0.5F, part(1) - 0.5F, part(1) - 0.5F} * radius, radius, PaneKind::shape);
        const Vec3 middle = (round.low + round.high) * 0.5F;
        const auto cuts = [&](const Pane& other) { return std::ranges::all_of(std::array<std::size_t, 3>{0, 1, 2}, [&](std::size_t k) { return three(round.low)[k] <= three(other.high)[k] && three(round.high)[k] >= three(other.low)[k]; }); };
        const auto cuts_ball = [&](const Pane& other) {
            const Vec3 way = (other.low + other.high) * 0.5F - middle;
            const float far = std::sqrt(dot(way, way)), edge = (other.high.x - other.low.x) * 0.5F;
            return far - edge < radius && (far + edge > radius || !holds(box_of(round), (other.low + other.high) * 0.5F));  // or its box says too little
        };
        if (std::ranges::none_of(world.surfaces, cuts) && std::ranges::none_of(world.sections, [&](const std::vector<Pane>& panes) { return std::ranges::any_of(panes, cuts); }) && std::ranges::none_of(world.things, cuts_ball)) {
            world.things.push_back(round);
            ++found, ++world.round_the_eye;
        }
    }
    std::ranges::sort(world.things, std::greater{}, [](const Pane& one) { return dot(one.low + one.high, one.low + one.high); });
    for (std::uint32_t i = 0; i < world.things.size(); ++i) {
        world.things[i].first = i;
    }
    return world;
}

// Whether `far`, which should have come before `near`, may hide something that may hide something, and so on, that may hide `near`: then no order is right.
bool in_a_ring(const std::vector<Pane>& all, const Pane& far, const Pane& near) {
    std::vector<const Pane*> reached{&far};
    for (std::size_t i = 0; i < reached.size(); ++i) {
        for (const Pane& next : all) {
            if (!next.is_thing() && !std::ranges::contains(reached, &next) && may_hide(*reached[i], next)) {
                reached.push_back(&next);
            }
        }
    }
    return !far.is_thing() && !near.is_thing() && std::ranges::contains(reached, &near);
}

void test_looks() {
    Dice dice;
    PaneOrder order;
    std::size_t rings = 0, round_the_eye = 0, surfaces = 0, pairs = 0, wrong = 0, worlds_wrong = 0;
    for (int n = 0; n < 300; ++n) {
        World world = some_world(dice);
        order.clear();
        std::uint32_t number = 0;
        for (std::vector<Pane>& panes : world.sections) {
            for (Pane& pane : panes) {
                pane.first = 2 * number++;  // no two follow one another
            }
            order.sort_section(panes);
            order.add_section(panes);
        }
        surfaces += world.surfaces.size();
        for (const Pane& surface : world.surfaces) {
            order.add_surface(surface);
        }
        for (const Pane& thing : world.things) {
            order.add_thing(thing, box_of(thing));
        }
        round_the_eye += world.round_the_eye;
        const std::vector<Pane> all(order.order().begin(), order.order().end());
        std::vector<Pane> single;
        for (const Pane& pane : all) {  // things that follow one another are one in the order
            for (std::uint32_t i = 0; i < pane.count; ++i) {
                single.push_back(pane.kind == PaneKind::shape ? world.things[pane.first + i] : pane);
            }
        }
        CHECK(single.size() == number + world.surfaces.size() + world.things.size());
        const std::size_t before = wrong;
        for (int look = 0; look < 1500; ++look) {
            const Vec3 way = unit({static_cast<float>(dice.next(2000)) - 999.5F, static_cast<float>(dice.next(2000)) - 999.5F, static_cast<float>(dice.next(2000)) - 999.5F});
            float last = 1e9F;
            const Pane* before_it = nullptr;
            for (const Pane& pane : single) {
                if (const float at = met(pane, way); at > 0) {
                    ++pairs;
                    if (at > last) {
                        ++(in_a_ring(single, pane, *before_it) ? rings : wrong);
                    }
                    last = at, before_it = &pane;
                }
            }
        }
        worlds_wrong += wrong > before ? 1U : 0U;
    }
    std::println("{} panes met by looks, {} sheets of water and {} balls round the eye among them, {} of them drawn after a nearer one, in {} of 300 worlds", pairs, surfaces, round_the_eye, wrong, worlds_wrong);
    CHECK(pairs > 100'000 && surfaces > 100 && round_the_eye > 100);
    std::println("and {} of panes that stand in a ring", rings);
    CHECK(wrong == 0 && rings < 20);
}

// A lake under a window of a far house, both below the eye, over glass that lies in it near by: it comes between them, though the far section was added first.
void test_lake() {
    const Pane window{.low = {-2, -1.5F, -30}, .high = {2, -0.5F, -30}}, lake{.low = {-50, -2, -60}, .high = {50, -2, 1}, .kind = PaneKind::water_surface}, under{.low = {-2, -3, -8}, .high = {2, -3, -4}};
    PaneOrder order;
    order.add_section(std::array{window});
    order.add_section(std::array{Pane{.low = under.low, .high = under.high, .first = 9}});
    order.add_surface(lake);
    const std::span<const Pane> all = order.order();
    CHECK(all.size() == 3 && all[0].low.y == under.low.y && all[1].kind == PaneKind::water_surface && all[2].low.y == window.low.y);
}

// A bottle in a tram whose windows are nearer by their middle; what stands beside it, which its box does not hold though a ball round it would; and liquid in a
// bottle, seen from below.
void test_in_each_other() {
    const auto thing = [](PaneOrder& order, std::uint32_t number, Vec3 low, Vec3 high) { order.add_thing({.low = low, .high = high, .kind = PaneKind::shape, .first = number}, into_box({}, low, high)); };
    const auto as = [](PaneOrder& order, std::initializer_list<std::uint32_t> wanted) {
        std::vector<std::uint32_t> all;
        for (const Pane& pane : order.order()) {
            for (std::uint32_t i = 0; i < pane.count; ++i) {
                all.push_back(pane.first + i);
            }
        }
        return std::ranges::equal(all, wanted);
    };
    PaneOrder order;
    thing(order, 0, {-0.1F, -0.2F, -2.1F}, {0.1F, 0.2F, -1.9F});  // the bottle, 2 m ahead
    thing(order, 2, {-1.2F, -1, -4}, {1.2F, 1, 2});               // the tram
    thing(order, 4, {1.4F, -0.5F, -1.2F}, {2, 0.5F, 0});          // a car beside it
    CHECK(as(order, {4, 2, 0}));
    order.clear();
    thing(order, 0, {-0.1F, 2, -0.1F}, {0.1F, 2.4F, 0.1F});           // the bottle
    thing(order, 2, {-0.09F, 2.01F, -0.09F}, {0.09F, 2.15F, 0.09F});  // and what is in it
    CHECK(as(order, {2, 0}));
    order.clear();
    thing(order, 0, {-1, 1, -4}, {1, 3, -2}), thing(order, 2, {-0.5F, 1.5F, -3.5F}, {0.5F, 2.5F, -2.5F});  // one middle
    CHECK(as(order, {2, 0}));
    // A window of cells within the tram stands before the tram's own; one outside stands behind them, though the tram's middle lies beyond it.
    order.clear();
    order.add_section(std::array{Pane{.low = {3, -3, -4}, .high = {3, 3, -2}, .first = 6}});
    thing(order, 2, {-1.2F, -1, -14}, {8, 1, 1});
    CHECK(as(order, {2, 6}));
    order.clear();
    order.add_section(std::array{Pane{.low = {-9, -3, -5}, .high = {-4, 3, -5}, .first = 6}});
    thing(order, 2, {-1.2F, -1, -14}, {1.2F, 1, 1});
    CHECK(as(order, {6, 2}));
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

// As many as a large city has in view: glass in 10,000 places, a lake, and things that each have a box. The best of some runs: others work on this computer too.
std::vector<std::vector<Pane>> city(Dice& dice) {
    std::vector<std::pair<float, std::vector<Pane>>> sections;
    for (std::uint32_t n = 0; n < 2000; ++n) {
        const Vec3 corner{static_cast<float>(dice.next(60)) * 8 - 240, static_cast<float>(dice.next(8)) * 8 - 20, static_cast<float>(dice.next(60)) * 8 - 240};
        std::vector<Pane> panes;
        for (std::uint32_t i = 0; i < 5; ++i) {
            Three low = three(corner), high = three(corner + Vec3{8, 8, 8});
            low[i % 3] = high[i % 3] = low[i % 3] + static_cast<float>(1 + i);
            panes.push_back({.low = vec(low), .high = vec(high), .first = 2 * (n * 5 + i)});
        }
        sections.emplace_back(dot(corner, corner), panes);
    }
    std::ranges::sort(sections, std::greater{}, [](const auto& one) { return one.first; });
    std::vector<std::vector<Pane>> out;
    for (auto& [far, panes] : sections) {
        out.push_back(std::move(panes));
    }
    return out;
}

void test_quick(std::uint32_t many, [[maybe_unused]] double most) {
    Dice dice;
    const std::vector<std::vector<Pane>> sections = city(dice);
    std::vector<Pane> things;
    for (std::uint32_t i = 0; i < many; ++i) {
        things.push_back(ball({static_cast<float>(dice.next(4000)) / 10 - 200, static_cast<float>(dice.next(20)), static_cast<float>(dice.next(4000)) / 10 - 200}, 2, PaneKind::shape));
    }
    std::ranges::sort(things, std::greater{}, [](const Pane& one) { return dot(one.low + one.high, one.low + one.high); });
    std::vector<Placement> boxes;
    std::ranges::transform(things, std::back_inserter(boxes), box_of);
    PaneOrder order;
    double best = 1e9;
    for (int run = 0; run < 20; ++run) {
        auto again = sections;
        const auto from = std::chrono::steady_clock::now();
        order.clear();
        for (std::vector<Pane>& panes : again) {
            order.sort_section(panes);
            order.add_section(panes);
        }
        order.add_surface({.low = {-240, -6, -240}, .high = {240, -6, 240}, .kind = PaneKind::water_surface});
        for (std::size_t i = 0; i < things.size(); ++i) {
            order.add_thing(things[i], boxes[i]);
        }
        CHECK(order.order().size() > 200);
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
    std::println("10,000 panes of cells, a lake and {} things are in order after {:.2f} ms", many, best);
#ifdef NDEBUG
    CHECK(best < most);  // several times what it takes, for the computer may be busy
#endif
}

// Pools of all sizes on all floors, and water that falls: all together may ask no more than so much for a picture.
void test_pools() {
    Dice dice;
    std::size_t most = 0;
    for (int world = 0; world < 5; ++world) {
        PaneOrder order;
        for (std::vector<Pane>& panes : city(dice)) {
            order.sort_section(panes);
            order.add_section(panes);
        }
        for (std::uint32_t i = 0; i < 200; ++i) {
            Three low{}, high{};
            const std::size_t flat = dice.next(4) == 0 ? 2 * dice.next(2) : 1;
            for (std::size_t k = 0; k < 3; ++k) {
                low[k] = (k == 1 ? -20.0F : -240.0F) + static_cast<float>(dice.next(k == 1 ? 60 : 440)) + 0.05F;
                high[k] = k == flat ? low[k] : low[k] + static_cast<float>(2 + dice.next(k == 1 ? 20 : 200));
            }
            order.add_surface({.low = vec(low), .high = vec(high), .kind = PaneKind::water_surface, .first = 2 * i});
        }
        most = std::max(most, order.asked());
        CHECK(order.order().size() > 10'000);
    }
    std::println("200 pools among 10,000 panes: {} questions in a picture at most", most);
    CHECK(most > 0 && most <= 100'000);
}

}  // namespace

int main() {
    test_runs();
    test_large();
    test_lake();
    test_in_each_other();
    test_looks();
    test_pools();
    test_quick(200, 5);
    test_quick(2000, 50);
}
