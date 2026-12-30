#include "engine/view/blast.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

constexpr float kFalls = 9.81F;
constexpr float kLasts = 6;  // seconds, for one of size 1

// A number from 0 to 1 for each part of an explosion and each thing that is asked about it.
struct Chances {
    std::uint32_t seed;
    float operator()(int part, std::uint32_t which) const {
        std::uint32_t h = seed * 0x9e3779b9U + static_cast<std::uint32_t>(part) * 0x85ebca6bU + which * 0xc2b2ae35U;
        h = (h ^ (h >> 15)) * 0x2c1b3c6dU;
        h = (h ^ (h >> 12)) * 0x297a2d39U;
        return static_cast<float>((h ^ (h >> 15)) & 0xffffU) / 65535;
    }
    float between(int part, std::uint32_t which, float low, float high) const { return low + (high - low) * (*this)(part, which); }
    // Any direction from flat to straight up; the larger `steep`, the more of them go up.
    Vec3 upwards(int part, std::uint32_t which, float steep) const {
        const float up = std::pow((*this)(part, which), 1 / steep), round = 2 * std::numbers::pi_v<float> * (*this)(part, which + 1), out = std::sqrt(std::max(1 - up * up, 0.0F));
        return {out * std::cos(round), up, out * std::sin(round)};
    }
};

// So far something comes that the air slows down: fast at first, and then hardly at all.
float gone(float seconds, float slows) { return 1 - std::exp(-slows * seconds); }

// Fire first, and smoke once it has cooled. It is no round ball: it breaks out in some directions more than in others, and each of these arms
// rises and rolls by itself. `t` here and for the dust: seconds for an explosion of size 1. One four times as large takes twice as long for the same.
void add_fire(const Blast& b, const Chances& chance, float t, std::vector<Puff>& out) {
    constexpr int kArms = 13, kInEach = 7, kArm = 500;
    for (int i = 0; i < kArms * kInEach; ++i) {
        const int arm = kArm + i / kInEach;
        const float along = (static_cast<float>(i % kInEach) + chance(i, 2)) / kInEach;  // 0: in the middle of it all, 1: at the arm's end
        const Vec3 way = chance.upwards(arm, 0, 1.15F), aside = Vec3{chance(i, 8), chance(i, 9), chance(i, 10)} - Vec3{0.5F, 0.5F, 0.5F};
        const float reach = chance.between(arm, 2, 0.8F, 1.75F), went = gone(t, chance.between(arm, 3, 5, 8)), lives = chance.between(i, 3, 2.5F, kLasts), left = std::max(1 - t / lives, 0.0F);
        const float rises = chance.between(arm, 4, 0.55F, 1.15F) * (t - 0.45F * gone(t, 1.6F));  // hot gas is light; it needs a moment to get going
        const Vec3 off = way * (reach * along * went) + aside * (0.55F * went + 0.3F * t) + Vec3{0.12F * t, 0.3F + rises, 0};
        const float cools = chance.between(i, 4, 0.3F, 0.62F) * (1.2F - 0.5F * along), soot = chance.between(i, 5, 0.05F, 0.13F) + 0.045F * std::min(t, 3.0F);
        out.push_back({.at = b.at + off * b.size, .size = b.size * (0.24F + (0.58F - 0.3F * along) * went * chance.between(i, 6, 0.6F, 1.35F) + 0.14F * t), .colour = Vec3{1, 0.96F, 0.92F} * soot,
                       .thick = 5 * b.size * left * left / (1 + 1.2F * t), .kelvin = 300 + 2600 * std::exp(-t / cools), .ragged = 0.85F, .seed = chance(i, 7) * 50, .changed = 0.22F * t});
    }
}

void add_dust(const Blast& b, const Chances& chance, float t, std::vector<Puff>& out) {
    constexpr int kMany = 90, kFirst = 1000;
    if (b.dust == Vec3{}) {
        return;
    }
    for (int i = kFirst; i < kFirst + kMany; ++i) {
        const float round = 2 * std::numbers::pi_v<float> * (static_cast<float>(i - kFirst) + chance(i, 0)) / kMany, lives = chance.between(i, 1, 1.4F, 3.4F), left = std::max(1 - t / lives, 0.0F);
        const float out_there = (0.4F + chance.between(i, 2, 0.9F, 3.4F) * gone(t, 3.2F)), high = 0.12F + chance.between(i, 3, 0, 0.35F) * gone(t, 2) + 0.12F * t;
        out.push_back({.at = b.at + Vec3{std::cos(round) * out_there, high, std::sin(round) * out_there} * b.size, .size = b.size * (0.2F + chance.between(i, 5, 0.3F, 0.65F) * gone(t, 2.2F) + 0.1F * t), .colour = b.dust,
                       .thick = 0.68F * b.size * left * left * std::min(t * 25, 1.0F), .ragged = 0.85F, .seed = chance(i, 4) * 50, .changed = 0.15F * t});
    }
}

// Each flies in an arc and leaves smoke where it has been, which then stays there and spreads.
void add_burning_pieces(const Blast& b, const Chances& chance, float t, std::vector<Puff>& out) {
    constexpr int kMany = 9, kTrail = 48, kFirst = 2000;
    constexpr float kEach = 0.019F;  // seconds between two of a trail
    const float root = std::sqrt(b.size);  // twice as large in all ways: things then fly farther and take longer
    for (int i = kFirst; i < kFirst + kMany; ++i) {
        const Vec3 speed = chance.upwards(i, 0, 1.3F) * (chance.between(i, 2, 5, 9) * root);
        for (int k = 0; k < kTrail; ++k) {
            const float left_at = static_cast<float>(k) * kEach * root, age = t - left_at, part = static_cast<float>(k) / kTrail;
            const float high = 0.3F * b.size + speed.y * left_at - kFalls / 2 * left_at * left_at;
            if (age < 0 || high < 0) {
                break;
            }
            const float left = std::max(1 - age / (1.7F - part), 0.0F);
            const Vec3 strewn = Vec3{chance(i * 64 + k, 4), chance(i * 64 + k, 5), chance(i * 64 + k, 6)} - Vec3{0.5F, 0.5F, 0.5F};  // or it would look like a rope
            const Vec3 off = Vec3{speed.x * left_at, high + 0.3F * age, speed.z * left_at} + strewn * (b.size * (0.05F + 0.45F * gone(age, 1.2F)));
            out.push_back({.at = b.at + Vec3{off.x, std::max(off.y, 0.0F), off.z}, .size = b.size * ((0.13F - 0.07F * part) * chance.between(i * 64 + k, 7, 0.6F, 1.3F) + 0.24F * gone(age, 1.4F)), .colour = Vec3{0.2F, 0.19F, 0.18F},
                           .thick = 1.1F * left * left * left * (1 - 0.6F * part) * chance.between(i * 64 + k, 8, 0.2F, 1), .kelvin = 300 + 2300 * (1 - 0.4F * part) * std::exp(-age / 0.05F), .ragged = 0.9F, .seed = chance(i, 3) * 50 + 0.7F * static_cast<float>(k), .changed = 0.3F * age});
        }
    }
}

void add_sparks(const Blast& b, const Chances& chance, float t, std::vector<Puff>& out) {
    constexpr int kMany = 110, kFirst = 3000;
    const float root = std::sqrt(b.size);
    for (int i = kFirst; i < kFirst + kMany; ++i) {
        const float lives = chance.between(i, 0, 0.35F, 1.3F) * root;
        if (t >= lives) {
            continue;
        }
        constexpr float kSlows = 1.6F;
        const Vec3 speed = chance.upwards(i, 1, 0.9F) * (chance.between(i, 3, 5, 17) * root), now = speed * std::exp(-kSlows * t) - Vec3{0, kFalls * t, 0};
        const Vec3 off = speed * (gone(t, kSlows) / kSlows) + Vec3{0, 0.25F * b.size - kFalls / 2 * t * t, 0};
        if (off.y > 0) {
            out.push_back({.at = b.at + off, .size = 0.014F * root, .along = now * 0.011F, .colour = {}, .thick = 6, .kelvin = 2500 - 1200 * t / lives, .ragged = 0});
        }
    }
}

}  // namespace

float blast_lasts(const Blast& blast) { return kLasts * std::sqrt(blast.size); }

void show_blast(const Blast& b, float seconds, std::vector<Puff>& puffs, std::vector<Lamp>& lamps) {
    if (seconds < 0 || seconds >= blast_lasts(b)) {
        return;
    }
    const Chances chance{b.seed};
    const float slower = seconds / std::sqrt(b.size);
    add_dust(b, chance, slower, puffs);
    add_fire(b, chance, slower, puffs);
    add_burning_pieces(b, chance, seconds, puffs);
    add_sparks(b, chance, seconds, puffs);
    constexpr float kFlash = 0.07F, kLight = 1.2F;  // seconds
    if (seconds < kFlash) {
        const float left = 1 - seconds / kFlash;
        puffs.push_back({.at = b.at + Vec3{0, 0.4F * b.size, 0}, .size = b.size * (1.7F + 6 * seconds), .colour = {}, .thick = 5 * left * left, .kelvin = 2700, .ragged = 0});
    }
    if (seconds < kLight) {
        const float left = 1 - seconds / kLight, strong = 34 * std::exp(-seconds / 0.16F) + 5 * left * left;
        lamps.push_back({.at = b.at + Vec3{0, (0.7F + 0.8F * seconds) * b.size, 0}, .light = Vec3{1, 0.6F, 0.28F} * (strong * b.size * b.size), .reach = 14 * b.size, .shadows = true, .body = 0.6F * b.size});
    }
}

}  // namespace engine
