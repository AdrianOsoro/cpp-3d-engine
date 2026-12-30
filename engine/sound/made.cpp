#include "engine/sound/made.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace engine {

namespace {

constexpr float kRound = 2 * std::numbers::pi_v<float>, kGone = 6.9078F;  // e to the power of -6.9 is a thousandth: 60 dB

class Noise {
public:
    explicit Noise(std::uint32_t seed) : state_(seed * 2654435761U | 1U) {}
    float next() {  // -1 to 1
        state_ ^= state_ << 13U, state_ ^= state_ >> 17U, state_ ^= state_ << 5U;
        return static_cast<float>(state_ >> 8U) / 8388608.0F - 1;
    }

private:
    std::uint32_t state_;
};

Sound as_loud_as(Sound sound, float most) {
    float loudest = 1e-9F;
    for (const float number : sound.left) {
        loudest = std::max(loudest, std::abs(number));
    }
    for (float& number : sound.left) {
        number *= most / loudest;
    }
    return sound;
}
std::size_t numbers_in(float seconds) { return static_cast<std::size_t>(seconds * kSoundRate); }
float time_of(std::size_t i) { return static_cast<float>(i) / kSoundRate; }

}  // namespace

Sound struck(const Rings& rings, std::uint32_t seed) {
    Noise noise(seed);
    const float longest = *std::ranges::max_element(rings.seconds);
    Sound out;
    out.left.assign(numbers_in(std::max(longest, 4 * rings.knock_seconds)), 0);
    for (std::size_t tone = 0; tone < rings.tones.size(); ++tone) {
        if (rings.loud[tone] <= 0) {
            continue;
        }
        // No two crates are alike, and none is struck at the same place twice.
        const float hertz = rings.hertz * rings.tones[tone] * (1 + 0.03F * noise.next()), loud = rings.loud[tone] * (1 + 0.4F * noise.next());
        for (std::size_t i = 0; i < out.left.size() && hertz < kSoundRate * 0.45F; ++i) {
            const float t = time_of(i);
            out.left[i] += loud * std::exp(-kGone * t / rings.seconds[tone]) * std::sin(kRound * hertz * t);
        }
    }
    float past = 0;
    for (std::size_t i = 0; i < out.left.size(); ++i) {
        const float t = time_of(i);
        past += (noise.next() - past) * 0.5F;
        out.left[i] += 2 * rings.knock * std::exp(-t / rings.knock_seconds) * past;
    }
    for (std::size_t i = 0, end = std::min<std::size_t>(200, out.left.size()); i < end; ++i) {  // to nothing, without a step
        out.left[out.left.size() - 1 - i] *= static_cast<float>(i) / 200;
    }
    return as_loud_as(std::move(out), 0.9F);
}

Sound bang(std::uint32_t seed) {
    constexpr float kSeconds = 3.5F;
    Noise noise(seed);
    Sound out;
    out.left.resize(numbers_in(kSeconds));
    float low = 0, lower = 0, crack = 0, swell = 0;
    for (std::size_t i = 0; i < out.left.size(); ++i) {
        const float t = time_of(i), is = noise.next();
        // The roar gets duller as the fire cools: what a low-pass lets through sinks from 900 to 60 hertz.
        const float open = 1 - std::exp(-kRound * (60 + 840 * std::exp(-t / 0.25F)) / kSoundRate);
        low += (is - low) * open, lower += (low - lower) * open;
        crack += (is - crack) * 0.7F;
        swell += (noise.next() - swell) * 0.0004F;  // rolls a little
        const float body = std::sin(kRound * (38 * t + 12 * (1 - std::exp(-t / 0.06F)))) * std::exp(-t / 0.35F);
        out.left[i] = 1.2F * crack * std::exp(-t / 0.012F) + lower * (6 + 160 * swell) * std::exp(-t / 0.7F) + 0.8F * body;
        out.left[i] = std::tanh(1.4F * out.left[i]) * std::min(1.0F, (kSeconds - t) / 0.5F);
    }
    return as_loud_as(std::move(out), 0.95F);
}

Sound motor(std::uint32_t seed) {
    // Four strokes: each cylinder fires every second turn, so at 25 turns a second there are 50 bangs. Eight rounds of all four, and none quite like another.
    constexpr std::size_t kBangs = 32, kEach = kSoundRate / 50;
    Noise noise(seed);
    Sound out;
    out.left.assign(kBangs * kEach, 0);
    for (std::size_t bang = 0; bang < kBangs; ++bang) {
        const float loud = 1 + 0.12F * noise.next() + (bang % 4 == 0 ? 0.15F : 0), late = 20 * noise.next() + 20;
        for (std::size_t i = 0; i < 5 * kEach; ++i) {  // it rings on in the exhaust while the next ones come, and round the seam
            const float t = time_of(i);
            const float rings = std::sin(kRound * 62 * t) * std::exp(-t / 0.02F) + 0.5F * std::sin(kRound * 148 * t) * std::exp(-t / 0.012F) + 0.22F * std::sin(kRound * 410 * t) * std::exp(-t / 0.005F);
            out.left[(bang * kEach + static_cast<std::size_t>(late) + i) % out.left.size()] += loud * rings;
        }
    }
    return as_loud_as(std::move(out), 0.8F);
}

Sound squeal(std::uint32_t seed) {
    // The rubber sticks and lets go some 900 times a second, never quite evenly. All its tones go round a whole number of times, so there is no seam.
    constexpr float kSeconds = 2;
    Noise noise(seed);
    Sound out;
    out.left.assign(numbers_in(kSeconds), 0);
    for (int tone = 0; tone < 40; ++tone) {
        const float many = tone < 24 ? 1 : 2;  // the octave above it
        const float hertz = std::round((880 + 70 * noise.next()) * many * kSeconds) / kSeconds, begins = kRound * noise.next(), loud = (0.6F + 0.4F * noise.next()) / many;
        for (std::size_t i = 0; i < out.left.size(); ++i) {
            out.left[i] += loud * std::sin(kRound * std::fmod(hertz * time_of(i), 1.0F) + begins);
        }
    }
    return as_loud_as(std::move(out), 0.8F);
}

}  // namespace engine
