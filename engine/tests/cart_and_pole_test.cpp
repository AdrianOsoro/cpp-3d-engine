// A slider, a hinge and a motor together: the pole is swung up, kept upright, struck, and put back when it falls.
#include <cmath>
#include <numbers>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/tools/lab/cart_and_pole.hpp"

using namespace engine;
using lab::CartAndPole;
using lab::PoleKeeper;
using lab::Seen;
using Does = PoleKeeper::Does;

namespace {

constexpr float kStep = 1.0f / 60, kPi = std::numbers::pi_v<float>;

struct Played {
    rigid::World world;
    CartAndPole rig{world, {0, 1.5, 0}};
    PoleKeeper keeper{rig.numbers(), kStep};
    float farthest = 0;

    void step() {
        rig.push(keeper.push(rig.seen()));
        world.step(kStep);
        farthest = std::max(farthest, std::abs(rig.seen().at));
    }
    int until(Does does, int most) {
        for (int i = 0; i < most; ++i) {
            if (keeper.does() == does) {
                return i;
            }
            step();
        }
        return most;
    }
};

// What the formulas promise for a pole that swings a little under a cart that is held.
void test_swings_as_its_numbers_say() {
    rigid::World world;
    CartAndPole rig(world, {0, 1.5, 0});
    CHECK(std::abs(std::abs(rig.seen().angle) - kPi) < 1e-4f && std::abs(rig.seen().at) < 1e-6f);
    world.push(rig.ball(), {0.25f, 0, 0});
    rig.brake();
    int first = 0, last = 0, turns = 0;
    float before = rig.seen().spin;
    for (int i = 1; i <= 1200; ++i) {
        world.step(kStep);
        const float now = rig.seen().spin;
        if (before < 0 && now >= 0) {
            first = first == 0 ? i : first, last = i, ++turns;
        }
        before = now;
    }
    const lab::CartNumbers& n = rig.numbers();
    const float takes = static_cast<float>(last - first) * kStep / static_cast<float>(turns - 1), should = 2 * kPi * std::sqrt(n.inertia / (n.pole * n.gravity * n.to_middle));
    std::println("cart {:.2f} kg, pole {:.2f} kg: it swings in {:.3f} s, by the formula in {:.3f}", n.cart, n.pole, takes, should);
    CHECK(turns > 5 && std::abs(takes - should) < 0.01f * should);
}

void test_keeps_it_upright() {
    Played p;
    const int up = p.until(Does::balances, 1800);
    for (int i = 0; i < 600; ++i) {
        p.step();
    }
    const Seen still = p.rig.seen();
    const auto& g = p.keeper.gains();
    std::println("answers: {:.1f} N a metre, {:.1f} N a metre a second, {:.1f} N a radian, {:.1f} N a radian a second", g[0], g[1], g[2], g[3]);
    std::println("up after {:.1f} s; ten seconds later {:.4f} degrees and {:.2f} mm off; the cart went {:.2f} m far", static_cast<float>(up) * kStep, still.angle * 180 / kPi, still.at * 1000, p.farthest);
    CHECK(up < 900 && p.keeper.does() == Does::balances && std::abs(still.angle) < 0.002f && std::abs(still.at) < 0.005f && p.farthest < CartAndPole::kReach - 0.05f);
    // How hard a blow on the ball does it stand?
    float stands = 0;
    for (float blow = 0.1f; blow < 3; blow += 0.1f) {
        Played q;
        q.until(Does::balances, 1800);
        for (int i = 0; i < 300; ++i) {
            q.step();
        }
        q.world.push(q.rig.ball(), {blow, 0, 0});
        for (int i = 0; i < 400; ++i) {
            q.step();
        }
        if (q.keeper.does() != Does::balances || q.keeper.since() < 600) {
            break;
        }
        stands = blow;
    }
    std::println("it stands a blow of {:.1f} N s on the ball", stands);
    CHECK(stands >= 0.4f);
    // A harder one throws it over, and it is put back.
    p.world.push(p.rig.ball(), {4, 0, 0});
    CHECK(p.until(Does::fallen, 120) < 120);
    CHECK(p.until(Does::balances, 2400) < 2400);
}

// Without an answer the cart stands.
void test_brakes() {
    Played p;
    p.until(Does::swings_up, 200);
    for (int i = 0; i < 40; ++i) {
        p.step();
    }
    p.rig.brake();
    for (int i = 0; i < 30; ++i) {
        p.world.step(kStep);
    }
    CHECK(std::abs(p.rig.seen().speed) < 0.01f);
}

}  // namespace

int main() {
    test_swings_as_its_numbers_say();
    test_keeps_it_upright();
    test_brakes();
    std::println("cart_and_pole: all good");
}
