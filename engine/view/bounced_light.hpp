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
// What nobody has to work out twice is kept: what each probe sees, as long as the same things stand there, and what each lamp gives, as long as it stays where it is.
//
// Walls between probes keep their light apart (probe_walls.hpp). What it does not know: things that move. They get this light, but throw none.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/lamps.hpp"
#include "engine/view/model.hpp"
#include "engine/view/light_probes.hpp"
#include "engine/view/shape.hpp"
#include "engine/view/triangle_tree.hpp"

namespace engine {

class BouncedLight {
public:
    // `box`: of the fine grid. Throws std::invalid_argument if it has fewer than two probes one way, more than 2^20 of them, or no size.
    explicit BouncedLight(const ProbeBox& box);

    // Something that stands still. `colour`: how much of the light it throws back, on average over its picture, and no more than kMostBack counts; `shines`: as Surface::shines. What only shows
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
    // the same box, and it is always the same other one. Nothing that stands there is copied, so it takes no longer for a million triangles.
    void stand_as(const BouncedLight& other);
    // The light of that day. Measured on 16 threads of a Ryzen 7 that others used too, for 2,800 probes in a street, the coarse grid among them: 0.2 s the first time, when each
    // probe looks round, 0.15 s under another sun, and for each new lamp that reaches 24 metres 10 ms more, once. Two threads beside a game (LightBeside) take 1.2 s under
    // another sun, and 4 s the first time for a million triangles. bounced_light_test and light_beside_test print what it is on this computer.
    // If memory runs out it throws, last() stays what it was, and the next call begins anew with what was missing.
    LightProbes under(const Daylight& day, Jobs& jobs);
    LightProbes last() const;
    const ProbeBox& box() const { return box_; }
    std::size_t triangles() const { return triangles_; }
    // Another number after everything that changes what stands there or what lights it.
    std::uint64_t revision() const { return revision_; }
    static constexpr float kMostBack = 0.98F;  // fresh snow. What threw back all would fill a closed room with light without end
    // Whether walls keep the light of the probes behind them away. Without it light comes through those that are thinner than half the way between two probes.
    void heed_walls(bool heeds) { heeds_walls_ = heeds, round_ = nullptr, ++revision_, ++standing_; }

private:
    static constexpr std::size_t kRays = 256;  // from each probe
    static constexpr int kMostTimes = 64;      // light goes on from wall to wall until hardly any is left, but no more often than this
    struct Colours {
        Vec3 throws_back, shines, normal;
        bool by_day = true;  // what it shines with is counted in Daylight::glowing
    };
    struct Part {
        std::vector<Vec3> corners;  // three for each triangle, from the box's low corner
        std::vector<Colours> colours;
    };
    // What each probe sees, and what stands between them.
    struct Round {
        TriangleTree tree;
        std::vector<Colours> colours;
        std::vector<TriangleTree::Hit> seen;  // kRays for each probe
        std::vector<Probe> dark;              // the probes without light: which of them count
        ProbeWalls walls;
        std::vector<std::uint8_t> holds;
    };
    // What the walls throw on to the probes of a lamp that gives white light of 1, the first time. A lamp that only changes its colour needs no new one.
    struct OfLamp {
        Place at;
        float reach = 0, body = 0;
        std::vector<std::pair<std::uint32_t, std::array<Vec3, 6>>> gives;  // those probes that get any
    };
    struct Done {
        std::shared_ptr<const Round> round;
        std::vector<Probe> probes;  // first those of the fine grid
        std::shared_ptr<const ProbePicture> picture;
    };
    void add_as(const Shape& shape, const Transform& at, const Colours& colours);
    std::shared_ptr<const Round> look_round(Jobs& jobs) const;
    void ask_lamps(Jobs& jobs);
    OfLamp ask(const Lamp& lamp, Jobs& jobs) const;
    std::vector<Probe> shine_on(const Daylight& day, Jobs& jobs) const;
    void gather(const Daylight& day, std::span<const Probe> first, std::span<const Probe> before, std::span<Probe> now, Jobs& jobs) const;
    std::size_t fine() const;  // so many of the probes are in the fine grid; the others follow
    std::size_t count() const;
    LightProbes split(std::span<const Probe> all, const Round& round) const;
    Vec3 probe_at(std::size_t number) const;  // from the box's low corner

    ProbeBox box_, wide_;
    std::vector<std::shared_ptr<Part>> parts_;
    mutable bool handed_on_ = false;  // the last of them belongs to another as well, so what comes now goes into a new one
    std::size_t triangles_ = 0;
    std::uint64_t revision_ = 0, standing_ = 0;  // the second: of what stands there, without the lamps
    bool heeds_walls_ = true;
    std::array<Vec3, kRays> rays_{};
    std::array<float, 6> leans_{};  // how much all rays together lean to each side
    std::vector<Lamp> lamps_;
    std::shared_ptr<const Round> round_;  // none: not known yet
    std::vector<OfLamp> of_lamps_;        // as lamps_ once under() has asked them; before that perhaps those of earlier ones
    Done done_;
};

}  // namespace engine
