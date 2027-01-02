// Things that break: a tower whose legs are cut through, a fence that a car hits, a shelf with too much on it.
//
// Such a thing is a plan of solids and of the seams that hold them together, each as strong as its material. As long as it holds it is one body
// (World::add_whole). After each step it is reckoned what every seam bears of its own weight, of what lies on it, of blows and of its own swing (stress.hpp).
// One that bears too much opens; what it held goes to the others, which may be too much for those. What hangs together no longer
// becomes bodies of their own, and those can break again when they hit the ground.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/rigid/breaking/stress.hpp"
#include "engine/rigid/shapes/weight.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct Strength {  // what a seam bears, in newtons for each square metre
    float pull = 0, press = 0, shear = 0;
};
constexpr Strength wood_joint{3e6f, 2e7f, 3e6f};  // glued, pegged or nailed; wood itself bears about 40, 40 and 7 million along its grain
constexpr Strength mortar{2e5f, 5e6f, 3e5f};      // between bricks

struct BreakPart {
    Solid solid;
    Local at;            // as the plan sees it
    float density = 500;
    float friction = 0.6f;
    bool held = false;   // by the earth: it never moves
};
struct BreakSeam {
    Seam seam;           // as the plan sees it
    Strength strength;
};
struct BreakPlan {
    std::vector<BreakPart> parts;
    std::vector<BreakSeam> seams;
    // Seconds that a blow lasts. The world stops things at once, but true ones give, and the longer that takes the smaller the force: half a swing of
    // a wooden floor or fence takes about 15 ms, of a brick wall 5, of thin steel sheet 30.
    float blow = 0.015f;
};

// Adds a seam wherever two boxes of the plan lie flush against each other, as large as what they share, unless a seam joins
// them already. Boxes that are turned against each other have none: for those add a nail().
void join_flush(BreakPlan& plan, const Strength& strength, float gap = 0.004f);
// A square seam of `wide` x `wide` metres at `at`, across `along`.
BreakSeam nail(std::uint32_t one, std::uint32_t two, Vec3 at, Vec3 along, float wide, const Strength& strength);
// Boxes one behind the other from `from` to `to`, joined to each other, and which of them they are. A beam breaks only where it has a seam, so it takes several.
std::vector<std::uint32_t> add_beam(BreakPlan& plan, Vec3 from, Vec3 to, Vec3 up, float wide, float high, int pieces, const Strength& strength, float density = 500);

class Breakable {
public:
    // Puts it into the world. Throws std::invalid_argument if the plan has no parts or a seam that joins nothing.
    Breakable(World& world, BreakPlan plan, const Transform& where = {});

    // Call it after each step of the world.
    void act(World& world);

    // Opens every seam that a round saw blade of this radius would go through, and cuts beams in two that have no seam there; how many of both. It turns
    // so much to dust as it is `thick`. What is cut still stands on what is below it: to fell a tower, take a notch out of the side to which it shall fall.
    int cut(World& world, Place middle, Vec3 across, float radius, float thick = 0.003f);
    void take_out(World& world, std::size_t part);  // it is gone: a block that somebody mines

    std::size_t parts() const { return plan_.parts.size(); }
    const BreakPlan& plan() const { return plan_; }        // cuts make it longer
    BodyId body(std::size_t part) const { return body_[part]; }  // the limb that it is now; one that is not alive once the part is gone
    std::size_t clumps() const { return clumps_.size(); }  // bodies that it consists of now
    std::size_t open_seams() const { return open_; }
    // 1: just about to break. For debug pictures.
    float strained(std::size_t seam) const { return strained_[seam]; }

    struct Broke {
        std::size_t seam;
        Place at;
        bool cut;  // and did not tear
    };
    std::span<const Broke> broke() const { return broke_; }  // in the last act(), for sounds and splinters
    int rounds() const { return rounds_; }                   // of reckoning in the last act()

private:
    struct Clump {
        BodyId body;
        Local plan;        // how the plan lies as the body sees it
        bool held = false;
        std::vector<std::uint32_t> parts, seams;
        std::unique_ptr<Stress> stress;
        std::vector<Load> loads, solved;  // of its parts, as the plan sees them: now, and when it was last reckoned
        bool changed = true;              // a seam has opened
        bool struck = false;              // one of the loads is a blow
        float kept = 1;                   // how much of its loads its seams passed on before the first of them tore
    };
    struct Moving {  // how something moves about a place
        Place middle;
        Vec3 velocity, spin;
    };
    void add_clump(World& world, const Transform& plan, std::vector<std::uint32_t> parts, const Moving& moving);
    void weigh(std::uint32_t part);
    static Transform plan_of(const World& world, const Clump& clump) { return world.where(clump.body) * clump.plan; }  // where the whole plan would be
    void find_loads(const World& world);
    void add_load(const World& world, std::uint32_t slot, Vec3 force, Vec3 turning);
    void swing(const World& world, Clump& clump) const;
    bool holds(const World& world, Clump& clump);
    void open(std::size_t seam, Place at, bool cut);
    std::vector<std::vector<std::uint32_t>> pieces_of(const Clump& clump) const;
    void take_back(World& world, std::span<const BodyId> falls) const;
    void fall_apart(World& world, std::size_t clump);
    bool saw_box(std::uint32_t part, Vec3 middle, Vec3 across, float radius, float thick);
    void lose(std::uint32_t part);

    BreakPlan plan_;
    std::vector<Weight> weight_;         // of each part
    std::vector<Mat3> heavy_;            // its inertia as the plan sees it
    std::vector<BodyId> body_;           // of each part
    std::vector<std::uint32_t> clump_;   // of each part
    std::vector<std::uint32_t> place_;   // of each part, in its clump
    std::vector<std::uint8_t> is_open_;  // each seam
    std::vector<float> strained_;
    std::vector<Clump> clumps_;
    std::vector<std::uint32_t> of_slot_; // which part a slot of the world is, plus one
    std::vector<Broke> broke_, cuts_;
    std::size_t open_ = 0;
    int rounds_ = 0;
    BodyId unsure_of_;  // the one of which most was left
    float unsure_ = 0;  // how much of the loads was left when one was asked before its balance was found, World::tell
};

}  // namespace engine::rigid
