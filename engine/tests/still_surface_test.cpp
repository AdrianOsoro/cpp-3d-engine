// The slow renderer's surfaces, without a picture: none sends back more than it gets, white ones send back all of it, and light goes each way as well as back.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>

#include "engine/still/chances.hpp"
#include "engine/still/scatter.hpp"
#include "engine/tests/check.hpp"

using namespace engine;
using namespace engine::still;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr Vec3 kUp{0, 1, 0};
constexpr int kLooks = kWatched ? 4096 : 65536;

Vec3 at_angle(float cosine, float round = 0) {
    const float flat = std::sqrt(1 - cosine * cosine);
    return {flat * std::cos(round), cosine, flat * std::sin(round)};
}

// What goes on of light that comes from everywhere alike, by the ways that on() chooses.
Vec3 sent_back(const Stuff& stuff, float across, bool within = false) {
    const Scatter scatter(stuff, kUp, at_angle(across), within);
    double red = 0, green = 0, blue = 0;
    for (int i = 0; i < kLooks; ++i) {
        Chances chances(7, 3, static_cast<std::uint32_t>(i), 1);
        const float which = chances.one();
        const Scatter::Goes goes = scatter.on(which, chances.two());
        red += static_cast<double>(goes.weight.x), green += static_cast<double>(goes.weight.y), blue += static_cast<double>(goes.weight.z);
    }
    return {static_cast<float>(red / kLooks), static_cast<float>(green / kLooks), static_cast<float>(blue / kLooks)};
}
// The same by asking every direction what it sends: no matter how on() chooses. And all chances together.
struct Asked {
    float light, chance;
};
Asked asked(const Stuff& stuff, float across, bool behind) {
    const Scatter scatter(stuff, kUp, at_angle(across));
    double light = 0, chance = 0;
    for (int i = 0; i < 4 * kLooks; ++i) {
        Chances chances(1, 2, static_cast<std::uint32_t>(i), 5);
        const auto [a, b] = chances.two();
        Vec3 way = at_angle(a, 2 * kPi * b);
        for (int side = 0; side <= (behind ? 1 : 0); ++side) {
            const Scatter::Sent sent = scatter.from(way);
            light += static_cast<double>(sent.light.x), chance += static_cast<double>(sent.chance);
            way.y = -way.y;
        }
    }
    const double whole = 2 * std::numbers::pi / (4 * kLooks);
    return {static_cast<float>(light * whole), static_cast<float>(chance * whole)};
}

Stuff white_metal(float rough) { return {.straight = {1, 1, 1}, .rough = rough, .inside = 0}; }
Stuff varnished(float rough) {
    Stuff stuff{.rough = rough};
    stuff.varnish = 1, stuff.varnish_rough = 0.1F;
    return stuff;
}
Stuff glass(float rough, Stuff::Glass kind) {
    Stuff stuff{.rough = rough};
    stuff.glass = kind, stuff.clear = 1;
    return stuff;
}

void white_things_send_back_all() {
    float worst = 0, worst_varnish = 0;
    for (const float rough : {0.0F, 0.1F, 0.25F, 0.5F, 0.75F, 1.0F}) {
        for (const float across : {0.05F, 0.2F, 0.5F, 0.8F, 1.0F}) {
            Stuff leaf{.rough = rough};
            leaf.leaf = 0.4F;
            for (const Stuff& stuff : {Stuff{.rough = rough}, white_metal(rough), varnished(rough), leaf}) {
                const float back = sent_back(stuff, across).x;
                float& of_these = stuff.varnish > 0 ? worst_varnish : worst;
                of_these = std::max(of_these, std::abs(back - 1));
                CHECK(back < 1.003F);
            }
        }
    }
    std::println("white furnace, 120 surfaces: at most {:.4f} off 1, with varnish {:.4f}", worst, worst_varnish);
    CHECK(worst < 0.005F && worst_varnish < 0.021F);
}

void glass_loses_nothing() {
    float worst = 0;
    for (const float rough : {0.0F, 0.05F, 0.3F, 0.6F}) {
        for (const float across : {0.2F, 0.6F, 1.0F}) {
            const float pane = sent_back(glass(rough, Stuff::Glass::pane), across).x, in = sent_back(glass(rough, Stuff::Glass::body), across).x, out = sent_back(glass(rough, Stuff::Glass::body), across, true).x;
            std::println("glass, rough {} across {}: pane {:.4f}, into a body {:.4f}, out of it {:.4f}", rough, across, pane, in, out);
            CHECK(std::max({pane, in, out}) < 1.01F);
            if (rough < 0.1F) {
                worst = std::max({worst, std::abs(pane - 1), std::abs(in - 1), std::abs(out - 1)});
            }
        }
    }
    CHECK(worst < 0.01F);

    // Straight on: 2r/(1+r) of both surfaces, with r = 0.04.
    const Stuff pane = glass(0, Stuff::Glass::pane);
    const float passes = let_pass(pane, 1);
    std::println("a pane mirrors {:.4f} straight on and lets {:.4f} through", 1 - passes, passes);
    CHECK(std::abs(1 - passes - 0.0769F) < 0.0005F);
}

void asking_and_choosing_agree() {
    float worst = 0, worst_chance = 0;
    for (const float rough : {0.3F, 0.6F, 1.0F}) {
        for (const float across : {0.15F, 0.5F, 1.0F}) {
            Stuff plain{.colour = {0.5F, 0.5F, 0.5F}, .rough = rough}, leaf = plain, coat = plain, pane = glass(rough, Stuff::Glass::pane);
            leaf.leaf = 0.3F, coat.varnish = 0.8F, coat.varnish_rough = 0.3F, pane.clear = 0.2F, pane.colour = {0.5F, 0.5F, 0.5F};
            for (const Stuff& stuff : {plain, white_metal(rough), leaf, coat}) {
                const Asked all = asked(stuff, across, stuff.leaf > 0);
                worst = std::max(worst, std::abs(all.light - sent_back(stuff, across).x)), worst_chance = std::max(worst_chance, all.chance - 1);
            }
            CHECK(asked(pane, across, false).light < 1);
        }
    }
    std::println("each direction asked against directions chosen: at most {:.4f} apart; chances add up to at most 1 + {:.4f}", worst, worst_chance);
    CHECK(worst < 0.01F && worst_chance < 0.005F);
}

// f(a, b) = f(b, a), where f is without the slant at which light arrives.
void light_goes_back_as_it_came() {
    float worst = 0;
    Stuff coat{.colour = {0.7F, 0.3F, 0.1F}, .rough = 0.4F};
    coat.varnish = 0.7F, coat.varnish_rough = 0.2F;
    Stuff pane = glass(0.3F, Stuff::Glass::pane);
    pane.clear = 0.4F;
    for (const Stuff& stuff : {Stuff{.colour = {0.7F, 0.3F, 0.1F}, .rough = 0.5F}, white_metal(0.8F), coat, pane}) {
        for (int i = 0; i < 500; ++i) {
            Chances chances(i, 0, 0, 9);
            const auto [a, b] = chances.two();
            const auto [c, d] = chances.two();
            const Vec3 one = at_angle(0.02F + 0.98F * a, 2 * kPi * b), two = at_angle(0.02F + 0.98F * c, 2 * kPi * d);
            const Vec3 there = Scatter(stuff, kUp, one).from(two).light * (1 / two.y), back = Scatter(stuff, kUp, two).from(one).light * (1 / one.y);
            const float off = most({std::abs(there.x - back.x), std::abs(there.y - back.y), std::abs(there.z - back.z)}) / std::max(most(there), 1e-3F);
            if (stuff.glass == Stuff::Glass::none) {
                worst = std::max(worst, off);
            }
        }
    }
    std::println("there and back: at most {:.5f} apart", worst);
    CHECK(worst < 0.002F);
}

void numbers_lie_evenly() {
    // Of 64 paths one lies in each of 64 equal parts, in each of the four numbers, and each pair of them in each of 8 x 8 squares.
    for (int pixel = 0; pixel < 20; ++pixel) {
        std::array<std::array<int, 64>, 4> parts{};
        std::array<int, 64> squares{};
        for (std::uint32_t i = 0; i < 64; ++i) {
            Chances chances(pixel, 5, i, 3);
            const auto [a, b] = chances.two();
            const auto [c, d] = chances.two();
            for (std::size_t k = 0; const float one : {a, b, c, d}) {
                CHECK(one >= 0 && one < 1);
                ++parts[k++][static_cast<std::size_t>(one * 64)];
            }
            ++squares[static_cast<std::size_t>(a * 8) * 8 + static_cast<std::size_t>(b * 8)];
        }
        CHECK(std::ranges::all_of(parts, [](const auto& one) { return std::ranges::all_of(one, [](int many) { return many == 1; }); }));
        CHECK(std::ranges::all_of(squares, [](int many) { return many == 1; }));
    }
}

}  // namespace

int main() {
    numbers_lie_evenly();
    white_things_send_back_all();
    glass_loses_nothing();
    asking_and_choosing_agree();
    light_goes_back_as_it_came();
}
