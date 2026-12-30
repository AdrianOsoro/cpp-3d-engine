// How an explosion looks: whether it is the same each time, stays above the ground, cools, and is gone in the end.
#include "engine/view/blast.hpp"

#include <algorithm>
#include <cmath>
#include <print>
#include <vector>

#include "engine/tests/check.hpp"

using namespace engine;

namespace {

struct Seen {
    std::vector<Puff> puffs;
    std::vector<Lamp> lamps;
};

Seen at(const Blast& blast, float seconds) {
    Seen out;
    show_blast(blast, seconds, out.puffs, out.lamps);
    return out;
}

float hottest(const Seen& seen) {
    float most = 0;
    for (const Puff& puff : seen.puffs) {
        most = puff.thick > 0 ? std::max(most, puff.kelvin) : most;
    }
    return most;
}

void test_blast() {
    const Blast blast{.at = {3000, 40, -9000}, .size = 2, .seed = 5};
    CHECK(at(blast, -0.01F).puffs.empty() && at(blast, -0.01F).lamps.empty());
    CHECK(at(blast, blast_lasts(blast)).puffs.empty() && at(blast, blast_lasts(blast)).lamps.empty());
    std::size_t most = 0;
    float thickest_at_end = 0;
    const int last = static_cast<int>(blast_lasts(blast) * 100) - 1;
    for (int i = 0; i <= last; ++i) {
        const float seconds = static_cast<float>(i) * 0.01F;
        const Seen seen = at(blast, seconds);
        most = std::max(most, seen.puffs.size());
        for (const Puff& puff : seen.puffs) {
            const Vec3 off = puff.at - blast.at;
            CHECK(std::isfinite(off.x) && std::isfinite(off.y) && std::isfinite(off.z) && std::isfinite(puff.kelvin));
            CHECK(off.y >= 0 && puff.size > 0 && puff.thick >= 0 && puff.kelvin < 4000);
            thickest_at_end = i == last ? std::max(thickest_at_end, puff.thick) : thickest_at_end;
        }
    }
    std::println("at most {} puffs; just before the end the thickest is {:.4f}", most, thickest_at_end);
    CHECK(most < 700 && thickest_at_end < 0.01F);  // it does not vanish with a jerk
    CHECK(hottest(at(blast, 0.05F)) > 2500 && hottest(at(blast, 4)) < 900);
    CHECK(at(blast, 0.05F).lamps.size() == 1 && at(blast, 2).lamps.empty());

    const Seen once = at(blast, 0.4F), again = at(blast, 0.4F), other = at({.at = blast.at, .size = 2, .seed = 6}, 0.4F);
    CHECK(std::ranges::equal(once.puffs, again.puffs, [](const Puff& a, const Puff& b) { return a.at == b.at && a.size == b.size && a.kelvin == b.kelvin; }));
    CHECK(!std::ranges::equal(once.puffs, other.puffs, [](const Puff& a, const Puff& b) { return a.at == b.at; }));
    CHECK(at({.at = blast.at, .dust = {}}, 0.4F).puffs.size() < at({.at = blast.at}, 0.4F).puffs.size());
}

// How much smoke there is: over all puffs, how much each hides times how large it looks.
float smoke_of(float size, float seconds) {
    float sum = 0;
    for (const Puff& puff : at({.at = {}, .size = size}, seconds).puffs) {
        sum += puff.kelvin < 900 ? (1 - std::exp(-puff.thick)) * puff.size * puff.size : 0;
    }
    return sum;
}

void test_more_explosive_more_smoke() {
    for (const float seconds : {1.0F, 2.0F, 3.0F}) {
        const float small = smoke_of(0.6F, seconds), usual = smoke_of(1, seconds), large = smoke_of(2, seconds);
        std::println("after {} s the smoke covers {:.2f}, {:.2f} and {:.2f} for sizes 0.6, 1 and 2", seconds, small, usual, large);
        CHECK(small * 2 < usual && usual * 4 < large);  // more than the area alone, which is 2.8 and 4 times as large
    }
    CHECK(smoke_of(0.6F, 5) == 0 && smoke_of(1, 5) > 0 && smoke_of(2, 7) > 0);
}

void test_glow() {
    CHECK(glow_of(300) == Vec3{} && glow_of(900) == Vec3{});
    Vec3 last{};
    for (float kelvin = 950; kelvin < 4000; kelvin += 50) {
        const Vec3 now = glow_of(kelvin);
        // Brighter with each step until a colour is full, and never blue.
        CHECK(now.x >= last.x && now.y >= last.y && now.z >= last.z && now.x >= now.y && now.y >= now.z);
        CHECK(kelvin > 2500 || (now.x > last.x && now.y > last.y && now.x > now.y && now.y > now.z));
        last = now;
    }
    CHECK(glow_of(1200).y < 0.3F * glow_of(1200).x && glow_of(2800).y > 0.8F * glow_of(2800).x);  // red, and nearly white
}

void test_noise() {
    const std::vector<unsigned char> noise = puff_noise();
    CHECK(noise.size() == 2U * kPuffNoise * kPuffNoise * kPuffNoise);
    // Where the picture ends and begins again there is no larger step than inside it.
    const auto step = [&](int from, int to, int which) {
        int largest = 0;
        for (int i = 0; i < kPuffNoise * kPuffNoise; ++i) {
            const auto texel = [&](int x) { return static_cast<int>(noise[static_cast<std::size_t>(2 * (i * kPuffNoise + x) + which)]); };
            largest = std::max(largest, std::abs(texel(from) - texel(to)));
        }
        return largest;
    };
    for (const int which : {0, 1}) {
        int inside = 0;
        for (int x = 1; x < kPuffNoise; ++x) {
            inside = std::max(inside, step(x - 1, x, which));
        }
        CHECK(step(kPuffNoise - 1, 0, which) <= inside && inside < 80);
    }
}

}  // namespace

int main() {
    test_blast();
    test_more_explosive_more_smoke();
    test_glow();
    test_noise();
    std::println("blast_test: all good");
}
