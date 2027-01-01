// What a game asks of the edges and the light in its pictures, and what of it there really is. One thing needs another, and a card may refuse: then the
// pictures come without it, and the log says so, or somebody would look for the mistake in their own game.
#pragma once

#include <algorithm>
#include <bit>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace engine {

struct Effects {
    std::optional<int> samples{};  // of each pixel along edges; none: as many as suit the rest
    bool smooth_over_time = false, occlusion = false, mirrors = false;
    friend bool operator==(const Effects&, const Effects&) = default;
};

inline constexpr int kUsualSamples = 4;
constexpr int samples_near(int asked) { return static_cast<int>(std::bit_floor(static_cast<unsigned>(std::clamp(asked, 1, 8)))); }  // there are 1, 2, 4 and 8

// A sentence for each thing that was asked for and is not there. `refused` is what the card said when it was asked for the first one that it did not do.
inline std::vector<std::string> not_done(const Effects& asked, const Effects& done, std::string_view refused = {}) {
    std::vector<std::string> out;
    if (asked.smooth_over_time && !done.smooth_over_time) {
        out.push_back(std::format("edges are not smoothed over time but with {} samples: {}", done.samples.value_or(kUsualSamples), refused));
    } else if (done.smooth_over_time && asked.samples.value_or(1) != 1) {
        out.push_back(std::format("edges are smoothed over time, so the {} samples that were asked for do not count", *asked.samples));
    }
    const int samples = asked.samples.value_or(kUsualSamples), there = done.samples.value_or(kUsualSamples);
    if (!done.smooth_over_time && there != samples) {
        out.push_back(std::format("{} samples were asked for and there are {}: {}", samples, there, there == samples_near(samples) ? "it can be 1, 2, 4 or 8" : "the card cannot do more"));
    }
    if (asked.occlusion && !done.occlusion) {
        out.push_back(std::format("no soft shade where things stand close together: {}", done.smooth_over_time ? refused : "it needs edges that are smoothed over time"));
    }
    if (asked.mirrors && !done.mirrors) {
        out.push_back(std::format("smooth things and water mirror only the sky: for more they need {}", done.smooth_over_time ? "the soft shade where things stand close together" : "edges that are smoothed over time"));
    }
    return out;
}

}  // namespace engine
