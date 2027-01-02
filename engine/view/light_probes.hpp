// Points in a grid, each of which knows how much light arrives there from every side, and what light a surface between them gets. Who works that out is
// BouncedLight (bounced_light.hpp); who shows it is a painter.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/maths.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/probe_walls.hpp"

namespace engine {

struct ProbeBox {
    Place low;           // where the first probe is: no more than half of `apart` over the floor, or nobody knows on which side of a wall the floor is
    Int3 counts{};       // how many there are each way, two at least
    float apart = 2;     // metres from one to the next
};

struct Probe {
    std::array<Vec3, 6> light{};  // on a face to each Side, as Daylight::sky_light
    float counts = 0;             // 1, or 0 for one that lies within something: nobody may use it
};

// What a painter gets. x goes fastest, then z, then y. It points into whoever made it.
struct ProbePicture;
struct LightProbes {
    ProbeBox box;
    std::span<const Probe> probes;  // none: there is no such light, only the sky
    ProbeBox wide{};
    std::span<const Probe> wide_probes{};  // of the coarse grid. None: beyond the box there is the sky at once
    const ProbeWalls* walls = nullptr;     // what stands between the probes of the fine grid; the coarse one is for what one sees from afar. None: nothing does
    std::span<const std::uint8_t> holds{};  // holding_corners() for each cube of the fine grid, x fastest, then z, then y. None: worked out whenever they are needed
    std::shared_ptr<const ProbePicture> picture{};  // all of it as the card wants it, if somebody has made that already (probe_picture.hpp)
    std::size_t count() const { return probes.size() + wide_probes.size(); }
};

// The eight probes of a cube as they count for one piece of it, see ProbeWalls; without `shares` for all of it. What a probe says that is not seen from there, or
// counts for nothing, is what the others say. A mean of their light, weighted by how near each is, divided by the mean of their `counts`, is the light in
// that piece. With walls all round and no probe within them there is none. Nothing: none of the eight counts at all, and they know nothing.
std::optional<std::array<Probe, 8>> as_seen(const ProbeBox& box, std::span<const Probe> probes, Int3 cube, const ProbeShares* shares);

// Which of the eight corners of a cube still say something far beyond the last probes: a bit for each, 0 beside a cube that walls cut or in which a probe does not
// count, for out there nobody knows which side of the wall a point is on. Without `walls`, as in the coarse grid, all do: what the living ones say is good enough from afar.
std::uint8_t holding_corners(const ProbeBox& box, std::span<const Probe> probes, const ProbeWalls* walls, Int3 cube);
std::vector<std::uint8_t> holding_corners(const ProbeBox& box, std::span<const Probe> probes, const ProbeWalls* walls);  // of all cubes

// The light from around on a dull face at a point: as shaders/probes.glsl. `to_eye`: the way to whoever looks, as long as 1, or nothing. In a corner it tells on which side of the other
// wall the point is, for rounding may put it behind that one, and the eye never sees what lies there.
Vec3 light_on(const LightProbes& all, const Daylight& day, Place point, Vec3 normal, Vec3 to_eye = {});
Vec3 light_within(const LightProbes& all, const Daylight& day, Vec3 at, Vec3 normal, Vec3 to_eye = {});  // `at`: from the low corner of the fine grid

}  // namespace engine
