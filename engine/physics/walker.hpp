// Someone who walks, runs, jumps, crouches, climbs, swims or flies. It hears only wishes ("forward", "jump"), and does not know
// whether they come from a keyboard, a gamepad, a test or a creature's own head.
#pragma once

#include <concepts>
#include <optional>
#include <span>
#include <utility>

#include "engine/base/bytes.hpp"
#include "engine/base/fixed_steps.hpp"
#include "engine/physics/bodies.hpp"

namespace engine {

struct Wishes {
    float forward = 0, right = 0;       // -1..1
    float turn_right = 0, turn_up = 0;  // radians since the last wishes
    bool jump = false, crouch = false, run = false;  // for as long as they last. In flight and in water jump is up, crouch is down
    bool fly = false;
    // Of the hands (see engine/hands).
    bool strike = false, use = false, pick = false;  // for as long as the button is held
    int slot = -1;   // 0..8 chooses this one of the row; -1 leaves it
    int scroll = 0;  // so many further along the row
};

struct Pace {
    // Metres a second. People walk at 1.4, but on a screen that feels like crawling.
    float walk = 4.3F, run = 7, crouch = 1.3F, swim = 2.4F, climb = 2.4F, fly = 12, fly_fast = 48;
    float jump_height = 1.3F;               // a little over a cell
    float grip = 14, grip_in_air = 2.5F;    // how quickly the speed becomes the wished one, by 1/e in 1/grip seconds
    std::int32_t height = grains_of(1.8), crouched_height = grains_of(1.5);
    float eyes = 1.62F, crouched_eyes = 1.3F;  // metres above the feet
};

// Half a metre, and a sixteenth for the edge of a path that lies that much lower than the ground beside it.
inline constexpr std::int32_t kStepHeight = grains_of(9.0 / 16);

struct Eye {
    Place at;
    float yaw = 0, pitch = 0;
    Vec3 forward() const;
};

struct Walker {
    Walker() { body.step = kStepHeight; body.steered = true; }
    Body body;
    float yaw = 0;    // radians; 0 looks north, growing to the right
    float pitch = 0;  // up is positive
    bool crouching = false;
    float eyes = Pace{}.eyes;  // metres above the feet
    float eyes_behind = 0;     // metres: after an edge the eyes follow smoothly

    Eye eye() const;
};
// All that the next step of this one depends on, to the last bit: whoever plays a game again compares it.
void put(ByteWriter& out, const Walker& walker);

void turn(Walker& walker, const Wishes& wishes);
// One step of the world, without turning.
void step_walker(Ground& ground, Walker& walker, const Wishes& wishes, const Pace& pace, const Nature& nature, float seconds);

// A whole crowd: turns and steps each one, on all threads. wishes[i] belongs to walkers[i].
void step_walkers(Jobs& jobs, const CellMap& map, const SolidTable& solids, std::span<Walker> walkers, std::span<const Wishes> wishes, const Pace& pace,
                  const Nature& nature, float seconds);

// Land that may change while one walks on it: it is asked again before every step.
template <typename T>
concept WalkedLand = requires(const T& land) {
    { land.cells() } -> std::same_as<const CellMap&>;
    { land.solids() } -> std::same_as<const SolidTable&>;
};
// Land with others on it. It is asked before every step how far this body may go in it.
template <typename T>
concept SharedLand = WalkedLand<T> && requires(const T& land, const Body& body) {
    { land.room(body) } -> std::same_as<Span3>;
};

// The one whose eyes the player looks through. Frames may be of any length: it walks in steps of 1/60 second, and the eye is
// drawn between them. It turns with every frame, because even a sixtieth of a second late can be felt there.
class Player {
public:
    explicit Player(Place feet, const Pace& pace = {}, const Nature& nature = {});

    // A game with a main loop that makes the steps (engine/app) turns the head once for each picture and calls step() for each step.
    void turn(const Wishes& wishes) { engine::turn(walker_, wishes); }
    template <WalkedLand Land>
    void step(const Land& land, const Wishes& wishes) {
        std::optional<Span3> room;
        if constexpr (SharedLand<Land>) {
            room = land.room(walker_.body);
        }
        step(land.cells(), land.solids(), room, wishes);
    }
    Eye eye(double share) const;  // on the way from the step before the last one (0) to the last one (1)

    // Or it counts the steps itself. after(walker, wishes) is called after each step with the wishes of that step, for whatever
    // else belongs to the steps. A button that went down and up within a short frame is there for one step.
    template <WalkedLand Land, std::invocable<const Walker&, const Wishes&> After>
    void frame(const Land& land, double seconds, const Wishes& wishes, After after) {
        hear(wishes);
        for (int left = steps_.add(seconds); left > 0; --left) {
            const Wishes now = next_wishes(wishes);
            step(land, now);
            after(std::as_const(walker_), now);
        }
    }
    // One step with exactly these wishes, looking there: for whoever plays again what was written down.
    template <WalkedLand Land>
    void repeat(const Land& land, const Wishes& wishes, float yaw, float pitch) {
        walker_.yaw = yaw;
        walker_.pitch = pitch;
        step(land, wishes);
    }
    void frame(const CellMap& map, const SolidTable& solids, double seconds, const Wishes& wishes);
    Eye eye() const { return eye(steps_.share()); }
    double share() const { return steps_.share(); }  // where the picture lies between the last two steps, for others that take the same steps
    void put(Place feet);  // somewhere else at once
    const Walker& walker() const { return walker_; }

private:
    void hear(const Wishes& wishes);
    Wishes next_wishes(const Wishes& wishes);
    void step(const CellMap& map, const SolidTable& solids, const std::optional<Span3>& room, const Wishes& wishes);

    Pace pace_;
    Nature nature_;
    Walker walker_;
    FixedSteps steps_;
    Place before_, now_;  // of the eyes, at the last two steps
    Wishes waiting_;       // what was pressed in frames that were too short for a step
};

}  // namespace engine
