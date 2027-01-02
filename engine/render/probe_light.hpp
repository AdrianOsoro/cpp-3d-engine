// The light that surfaces throw on each other, kept by itself: BouncedLight may go, or work out the next, while a picture still shows this.
#pragma once

#include <vector>

#include "engine/view/bounced_light.hpp"

namespace engine {

struct ProbeLight {
    ProbeBox box, wide;
    std::vector<Probe> probes, wide_probes;
    ProbeWalls walls;

    explicit ProbeLight(const LightProbes& all) : box(all.box), wide(all.wide), probes(all.probes.begin(), all.probes.end()), wide_probes(all.wide_probes.begin(), all.wide_probes.end()), walls(all.walls == nullptr ? ProbeWalls{} : *all.walls) {}
    LightProbes all() const { return {.box = box, .probes = probes, .wide = wide, .wide_probes = wide_probes, .walls = &walls}; }
};

}  // namespace engine
