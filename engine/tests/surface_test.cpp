// How surfaces throw light back, against the exact sums over all directions: nothing sends out more than arrives, mirrors lose nothing, the
// fitted curve is near what it stands for, and light may go either way.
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
float from_everywhere(const Material& m, Vec3 to_eye) {
    constexpr int kSteps = 400, kRound = 256;
    double sum = 0;
    const float even = std::max(m.rough, 0.06F), a = even * even;
    for (int i = 0; i < kSteps; ++i) {
        for (int k = 0; k < kRound; ++k) {
            const float u = (static_cast<float>(i) + 0.5F) / kSteps, round = (static_cast<float>(k) + 0.5F) / kRound * 2 * kPi;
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
                sum += static_cast<double>(back_from_sun(m, kUp, to_eye, to_light).x / kPi / chance);
            };
            if (along_half > 0) {
                add(half_way * (2 * along_half) - to_eye);
            }
            add(slantwise(std::sqrt(1 - u), round));
        }
    }
    return static_cast<float>(sum / (2.0 * kSteps * kRound));
}

}  // namespace

int main() {
    float worst = 0;
    for (const float rough : {0.05F, 0.1F, 0.25F, 0.5F, 0.75F, 1.0F}) {
        for (const float across : {0.1F, 0.3F, 0.6F, 0.95F}) {
            const Vec3 eye = slantwise(across);
            const Material metal{.red = 1, .green = 1, .blue = 1, .rough = rough, .metal = 1}, white{.red = 1, .green = 1, .blue = 1, .rough = rough}, black{.red = 0, .green = 0, .blue = 0, .rough = rough};
            const auto both = [&](const Material& m) {
                const FromAround around = back_from_around(m, across);
                return around.mirrored.x + around.inside.x;
            };
            for (const Material& m : {metal, white, black}) {
                const float exact = from_everywhere(m, eye), wanted = m == black ? both(m) : 1;  // white things keep nothing for themselves
                if (std::abs(exact - wanted) > std::abs(worst)) {
                    worst = exact - wanted;
                }
                CHECK(std::abs(exact - wanted) < 0.06F && std::abs(both(m) - wanted) < 0.01F);
            }
        }
    }

    std::println("light from everywhere: at most {:+.3f} from what the exact sums say", worst);
    // Light goes from the sun to the eye as it would from the eye to the sun, but for how slantwise it arrives. (For rough metal only nearly so:
    // what is given back to it depends on the eye alone.)
    const Material clay{.red = 0.7F, .green = 0.4F, .blue = 0.2F, .rough = 0.4F};
    const Vec3 one = slantwise(0.3F, 0.4F), two = slantwise(0.8F, 2.9F);
    CHECK(std::abs(back_from_sun(clay, kUp, one, two).x / two.y - back_from_sun(clay, kUp, two, one).x / one.y) < 0.002F);
    CHECK((back_from_sun(clay, kUp, one, {0, -1, 0}) == Vec3{}));

    // A smooth thing that mirrors the sky shows the sky; metal colours it, and a dull black one shows next to nothing.
    const Daylight& day = afternoon();
    const Material mirror{.red = 1, .green = 1, .blue = 1, .rough = 0, .metal = 1};
    const Vec3 down = unit({0.6F, -0.7F, 0.5F}), up{down.x, -down.y, down.z};  // away from the sun
    const Vec3 seen = thrown_back(day, mirror, kUp, down, 1), sky = sky_towards(day, up);
    CHECK(std::abs(seen.x - sky.x) < 0.05F * sky.x && std::abs(seen.z - sky.z) < 0.05F * sky.z);
}
