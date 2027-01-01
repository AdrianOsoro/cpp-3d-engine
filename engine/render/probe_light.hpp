// The light that surfaces throw on each other, kept by itself: BouncedLight may go, or work out the next, while a picture still shows this.
#pragma once

#include <vector>

#include "engine/view/bounced_light.hpp"

namespace engine {

struct ProbeLight {
    ProbeBox box;
    std::vector<Probe> probes;

    explicit ProbeLight(const LightProbes& all) : box(all.box), probes(all.probes.begin(), all.probes.end()) {}
    LightProbes all() const { return {box, probes}; }
};

}  // namespace engine
