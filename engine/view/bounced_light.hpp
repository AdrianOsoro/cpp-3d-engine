// The light that surfaces throw on each other, for any geometry: sun on the ground lights the door of a car from below, a red wall tints the pavement
// before it, and under a roof it is dark. For a box in the world a grid of points, called probes, each knows how much light arrives there from every
// side. What is drawn takes the mean of the eight probes round it. Round that grid lies a second one, four times as coarse, so that what one sees further off
// does not fall back to the light of the open sky at a line on the ground: what the last probes of the fine one say goes over slowly into what the coarse one
// says, and that into the sky.
//
// It is worked out on the processor, once for a scene and again whenever the sun has moved: rays from each probe say what it sees, what is seen is lit by
// the sun, the lamps, the sky and the probes near it, and so light goes from wall to wall. After Majercik, Guertin, Nowrouzezahrai and McGuire, "Dynamic Diffuse
// Global Illumination with Ray-Traced Irradiance Fields" (2019), but with six numbers for each probe instead of a small picture, as Daylight has them.
//
// Walls between probes keep their light apart (probe_walls.hpp). What it does not know: things that move. They get this light, but throw none.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/model.hpp"
#include "engine/view/probe_walls.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/triangle_tree.hpp"

namespace engine {

struct ProbeBox {
    Place low;           // where the first probe is
    Int3 counts{};       // how many there are each way, two at least
    float apart = 2;     // metres from one to the next
};

struct Probe {
    std::array<Vec3, 6> light{};  // on a face to each Side, as Daylight::sky_light
    float counts = 0;             // 1, or 0 for one that lies within something: nobody may use it
};

// What a painter gets. x goes fastest, then z, then y. It points into whoever made it.
struct LightProbes {
    ProbeBox box;
    std::span<const Probe> probes;  // none: there is no such light, only the sky
    ProbeBox wide{};
    std::span<const Probe> wide_probes{};  // of the coarse grid. None: beyond the box there is the sky at once
    const ProbeWalls* walls = nullptr;     // what stands between the probes of the fine grid; the coarse one is for what one sees from afar. None: nothing does
    std::size_t count() const { return probes.size() + wide_probes.size(); }
};

// The eight probes of a cube as they count for one piece of it, see ProbeWalls; without `shares` for all of it. What a probe says that is not seen from there, or
// counts for nothing, is what the others say. A mean of their light, weighted by how near each is, divided by the mean of their `counts`, is the light in
// that piece. With walls all round and no probe within them there is none. Nothing: none of the eight counts at all, and they know nothing.
std::optional<std::array<Probe, 8>> as_seen(const ProbeBox& box, std::span<const Probe> probes, Int3 cube, const ProbeShares* shares);

// The light from around on a dull face at a point: as shaders/probes.glsl.
Vec3 light_on(const LightProbes& all, const Daylight& day, Place point, Vec3 normal);

class BouncedLight {
public:
    // `box`: of the fine grid. Throws std::invalid_argument if it has fewer than two probes one way, more than 2^20 of them, or no size.
    explicit BouncedLight(const ProbeBox& box);

    // Something that stands still. `colour`: how much of the light it throws back, on average over its picture; `shines`: as Surface::shines. What only shows
    // where a lamp is should not shine here as well, or its light comes twice.
    void add(const Shape& shape, const Transform& at, Vec3 colour, Vec3 shines = {});
    void add_lit(const Shape& shape, const Transform& at, Vec3 light);  // something that only shines, with so much, whatever Daylight::glowing says
    // A model of boxes at rest. Its glass is left out.
    void add(const BoxModel& model, const Transform& at, std::size_t variant = 0);
    void clear();  // nothing stands there any more, and there are no lamps
    // All the lamps there are, instead of those of before. What they light throws their light on; what stands before one keeps it away, whether that lamp has
    // shadows on the card or not.
    void use_lamps(std::span<const Lamp> lamps);
    // From now on the same stands here as there, with the same lamps. Of something that has not changed since the last time nothing is worked out anew. Both have
    // the same box, and it is always the same other one.
    void stand_as(const BouncedLight& other);
    // The light of that day. The first time it takes longest, for then each probe looks round: 3,000 probes in a street about a tenth of a second.
    LightProbes under(const Daylight& day, Jobs& jobs);
    LightProbes last() const;
    const ProbeBox& box() const { return box_; }
    std::size_t triangles() const { return colours_.size(); }
    // Another number after everything that changes what stands there or what lights it.
    std::uint64_t revision() const { return revision_; }
    // Whether walls keep the light of the probes behind them away. Without it light comes through those that are thinner than half the way between two probes.
    void heed_walls(bool heeds) { heeds_walls_ = heeds, seen_.clear(), ++revision_, ++standing_; }

private:
    static constexpr std::size_t kRays = 256;  // from each probe
    static constexpr int kMostTimes = 64;      // light goes on from wall to wall until hardly any is left, but no more often than this
    struct Colours {
        Vec3 throws_back, shines, normal;
        bool by_day = true;  // what it shines with is counted in Daylight::glowing
    };
    void add_as(const Shape& shape, const Transform& at, const Colours& colours);
    void look_round(Jobs& jobs);
    void light_lamps(Jobs& jobs);
    Vec3 from_lamps(Vec3 at, Vec3 normal) const;
    void shine_on(const Daylight& day, Jobs& jobs);
    void gather(const Daylight& day, Jobs& jobs);
    bool still_changes() const;
    std::size_t fine() const;  // so many of the probes are in the fine grid; the others follow
    std::size_t count() const;
    LightProbes split(std::span<const Probe> all) const;
    Vec3 probe_at(std::size_t number) const;  // from the box's low corner

    ProbeBox box_, wide_;
    std::vector<Vec3> corners_;    // three for each triangle, from the box's low corner
    std::vector<Colours> colours_;
    std::uint64_t revision_ = 0, standing_ = 0;  // the second: of what stands there, without the lamps
    TriangleTree tree_;
    bool heeds_walls_ = true;
    ProbeWalls walls_;
    std::array<Vec3, kRays> rays_{};
    std::vector<TriangleTree::Hit> seen_;  // kRays for each probe
    std::vector<Lamp> lamps_;
    std::vector<Vec3> lamplight_;          // what the lamps give to what each ray meets, and it throws back; empty: not known yet
    std::vector<Vec3> sent_;               // the light that comes along each ray without the probes' own
    std::vector<Probe> probes_, before_;   // first those of the fine grid
};

}  // namespace engine
