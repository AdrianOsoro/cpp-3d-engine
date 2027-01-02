// How surfaces throw light back, against the exact sums over all directions: nothing sends out more than arrives, mirrors lose nothing, the
// table is what it stands for, and light may go either way.
#include <algorithm>
#include <cmath>
#include <numbers>
#include <print>

#include "engine/tests/check.hpp"
#include "engine/view/surface.hpp"

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr Vec3 kUp{0, 1, 0};

Vec3 slantwise(float across, float round = 0) {
    const float side = std::sqrt(std::max(0.0F, 1 - across * across));
    return {side * std::cos(round), across, side * std::sin(round)};
}

// Light of strength 1 from everywhere, thrown back to `to_eye`. Half of the directions are even ones, the other half lie closer the nearer
// they are to the direction of a mirror, or the sum would miss the bright spot of a smooth surface.
Vec3 from_everywhere(const Material& m, Vec3 to_eye, const StraightOn* mirrors = nullptr, int steps = 400) {
    const int kSteps = steps;
    constexpr int kRound = 256;
    double sum = 0, sum_green = 0, sum_blue = 0;
    const float even = std::max(m.rough, 0.06F), a = even * even;
    for (int i = 0; i < kSteps; ++i) {
        for (int k = 0; k < kRound; ++k) {
            const float u = (static_cast<float>(i) + 0.5F) / static_cast<float>(kSteps), round = (static_cast<float>(k) + 0.5F) / kRound * 2 * kPi;
            // Tiny mirrors as they are spread: each sends the eye's ray somewhere.
            const float c = std::sqrt((1 - u) / (1 + (a * a - 1) * u));
            const Vec3 half_way = slantwise(c, round);
            const float along_half = dot(half_way, to_eye);
            const auto add = [&](Vec3 to_light) {
                if (to_light.y <= 0) {
                    return;
                }
                const Vec3 h = unit(to_light + to_eye);
                const float d = a / ((1 - h.y * h.y) + h.y * h.y * a * a), hits = dot(h, to_eye);
                const float chance = 0.5F * to_light.y / kPi + (hits > 0 ? 0.5F * d * d / kPi * h.y / (4 * hits) : 0);
                const Vec3 back = (mirrors != nullptr ? back_from_sun(m, kUp, to_eye, to_light, *mirrors) : back_from_sun(m, kUp, to_eye, to_light)) * (1 / kPi / chance);
                sum += static_cast<double>(back.x), sum_green += static_cast<double>(back.y), sum_blue += static_cast<double>(back.z);
            };
            if (along_half > 0) {
                add(half_way * (2 * along_half) - to_eye);
            }
            add(slantwise(std::sqrt(1 - u), round));
        }
    }
    const double count = 2.0 * kSteps * kRound;
    return {static_cast<float>(sum / count), static_cast<float>(sum_green / count), static_cast<float>(sum_blue / count)};
}

// KHR_materials_ior and KHR_materials_specular: nothing gives back more than it gets, whatever they say; a white thing that mirrors all colours the same gives
// back all of it; and what they say when nobody says anything is what everything else does.
void test_mirrors() {
    const StraightOn usual = straight_on(1.5F, 1, {1, 1, 1}), none = straight_on(1, 1, {1, 1, 1}), water = straight_on(1.33F, 1, {1, 1, 1}), half = straight_on(1.5F, 0.5F, {2, 1, 0.5F}), much = straight_on(3, 0.8F, {9, 4, 1});
    CHECK(std::abs(usual.share.x - 0.04F) < 1e-6F && usual.flat == 1 && none.share.x == 0 && none.flat == 1 && std::abs(water.share.y - 0.02006F) < 1e-4F);
    CHECK(std::abs(half.share.x - 0.04F) < 1e-6F && std::abs(half.share.z - 0.01F) < 1e-6F && half.flat == 0.5F && much.share.x == 0.8F && std::abs(much.share.y - 0.8F) < 1e-6F && std::abs(much.share.z - 0.2F) < 1e-6F);
    float most = 0, least = 1, off_even = 0, off_usual = 0;
    for (const float rough : {0.05F, 0.25F, 0.5F, 0.75F, 1.0F}) {
        for (const float across : {0.1F, 0.3F, 0.6F, 0.95F}) {
            const Vec3 eye = slantwise(across);
            for (const float metal : {0.0F, 0.5F, 1.0F}) {
                const Material white{.red = 1, .green = 1, .blue = 1, .rough = rough, .metal = metal};
                for (const StraightOn& mirrors : {usual, none, water, half, much, straight_on(1.8F, 0, {1, 1, 1}), straight_on(2.5F, 1, {1, 1, 1}), straight_on(9, 1, {1, 1, 1})}) {
                    const Vec3 exact = from_everywhere(white, eye, &mirrors, 100);
                    const FromAround around = back_from_around(white, across, mirrors);
                    const Vec3 sum = around.mirrored + around.inside;
                    const bool even = mirrors.share.x == mirrors.share.z && metal != 0.5F;  // half a metal is none that there is, and keeps a part
                    most = std::max({most, exact.x, exact.y, exact.z, sum.x, sum.y, sum.z});
                    least = even ? std::min({least, exact.x, sum.x}) : least;
                    off_even = std::max({off_even, even ? std::abs(sum.x - 1) : 0, std::abs(exact.x - sum.x), std::abs(exact.z - sum.z)});
                }
                const Vec3 sun = slantwise(0.7F, 1);
                const Vec3 told = back_from_sun(white, kUp, eye, sun, usual), as_ever = back_from_sun(white, kUp, eye, sun);
                off_usual = std::max({off_usual, std::abs(told.x / as_ever.x - 1), std::abs(back_from_around(white, across, usual).inside.x - back_from_around(white, across).inside.x)});
            }
        }
    }
    std::println("with other mirrors: from {:.3f} to {:.3f} of what arrives comes back; the sums of all light from around are off by {:.3f}; what is usual by {:.4f}", least, most, off_even, off_usual);
    CHECK(most < 1.06F && least > 0.94F && off_even < 0.07F && off_usual < 0.01F);
}

// White things give back all that they get, whatever the angle, and black ones what back_from_around() says.
void test_furnace() {
    float worst = 0;
    for (const float rough : {0.06F, 0.1F, 0.17F, 0.25F, 0.4F, 0.5F, 0.66F, 0.75F, 0.9F, 1.0F}) {
        for (const float across : {0.1F, 0.2F, 0.3F, 0.45F, 0.6F, 0.8F, 0.95F}) {
            const Vec3 eye = slantwise(across);
            const Material metal{.red = 1, .green = 1, .blue = 1, .rough = rough, .metal = 1}, white{.red = 1, .green = 1, .blue = 1, .rough = rough}, black{.red = 0, .green = 0, .blue = 0, .rough = rough};
            for (const Material& m : {metal, white, black}) {
                const FromAround around = back_from_around(m, across);
                const float exact = from_everywhere(m, eye).x, both = around.mirrored.x + around.inside.x, wanted = m == black ? both : 1;
                if (std::abs(exact - wanted) > std::abs(worst)) {
                    worst = exact - wanted;
                }
                if (std::abs(exact - wanted) > 0.002F || std::abs(both - wanted) > 0.002F) {
                    std::println("{}, rough {}, cosine {}: {:.4f} comes back, {:.4f} is said, and it should be {:.4f}", m == metal ? "metal" : m == white ? "white" : "black", rough, across, exact, both, wanted);
                }
                CHECK(std::abs(exact - wanted) < 0.002F && std::abs(both - wanted) < 0.002F);
            }
        }
    }
    std::println("light from everywhere: at most {:+.4f} from what the exact sums say", worst);
}

// Light goes from the sun to the eye as it would from the eye to the sun, but for how slantwise it arrives.
void test_either_way() {
    float worst = 0;
    for (const float rough : {0.1F, 0.4F, 0.7F, 1.0F}) {
        for (const float metal : {0.0F, 0.5F, 1.0F}) {
            const Material clay{.red = 0.7F, .green = 0.4F, .blue = 0.2F, .rough = rough, .metal = metal};
            for (const float across : {0.1F, 0.3F, 0.7F}) {
                const Vec3 one = slantwise(across, 0.4F), two = slantwise(0.85F, 2.9F);
                const Vec3 there = back_from_sun(clay, kUp, one, two) * (1 / two.y), back = back_from_sun(clay, kUp, two, one) * (1 / one.y);
                worst = std::max({worst, std::abs(there.x - back.x), std::abs(there.y - back.y), std::abs(there.z - back.z)});
            }
            CHECK((back_from_sun(clay, kUp, slantwise(0.3F), {0, -1, 0}) == Vec3{}));
        }
    }
    std::println("there and back: off by {:.6f} at most", worst);
    CHECK(worst < 1e-4F);
}

}  // namespace

int main() {
    test_either_way();
    test_furnace();
    test_mirrors();

    // A smooth thing that mirrors the sky shows the sky; metal colours it, and a dull black one shows next to nothing.
    const Daylight& day = afternoon();
    const Material mirror{.red = 1, .green = 1, .blue = 1, .rough = 0, .metal = 1};
    const Vec3 down = unit({0.6F, -0.7F, 0.5F}), up{down.x, -down.y, down.z};  // away from the sun
    const Vec3 seen = thrown_back(day, mirror, kUp, down, 1), sky = sky_towards(day, up);
    CHECK(std::abs(seen.x - sky.x) < 0.05F * sky.x && std::abs(seen.z - sky.z) < 0.05F * sky.z);
}
