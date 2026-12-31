// What creatures see and hear. Nobody notices at once: from one look to the next they get surer of somebody, quickly of who stands close before them and
// slowly of who is far away or at the edge of their view. Whom they no longer see they keep in mind, with the place where that was, until they forget.
//
// To see is dear, because somebody has to find out whether a wall is in between. So each looks only in one step of several, and not all in the same one:
// every step costs about the same. This knows no world: whoever calls it says whether the view is clear. For any kind of game.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"
#include "engine/minds/squares.hpp"

namespace engine {

struct Watcher {
    Place eyes;
    Vec3 ahead{0, 0, -1};      // where they look, of length 1
    float far = 25;            // metres
    float wide = 1;            // radians to each side
    float feels = 1.5F;        // metres: who is so near is noticed from any side
    float hears = 1;           // 0: deaf; 2: twice as far as others
    std::uint32_t self = UINT32_MAX;  // which one they are among those that can be seen
};

struct Visible {
    Place middle;
    float half_height = 0.9F;  // of two rays one goes to the middle and one to a little below the top: over a low wall only the head shows
    float shows = 1;           // less for who crouches or stands in the dark, 0 for who is not to be seen
};

struct NoiseHeard {
    Place at;
    float carries = 10;        // metres at which somebody just hears it, with nothing in between
    std::uint32_t by = 0;      // which of those that can be seen
};

struct Noticed {
    std::uint32_t who = 0;
    float sure = 0;            // 0 to 1: at 1 they know
    float ago = 0;             // seconds since they last saw or heard it
    bool sees = false;         // at the last look
    Place at;                  // where that was
};

struct SenseRules {
    int every = 6;             // steps from one look to the next
    float soonest = 0.15F;     // seconds until somebody close is noticed,
    float latest = 2;          // and somebody at the far end
    float at_the_edge = 0.3F;  // of the view, against its middle: so much of what they notice there
    float heard = 0.5F;        // as sure as this one can be of what one only hears
    float through_walls = 0.5F;  // so much of its way a noise goes if something is in between
    float remembers = 6;       // seconds, after which one gets unsure
    float forgets = 4;         // seconds from sure to nothing
};

class Senses {
public:
    static constexpr std::size_t kMost = 6;  // so many each keeps in mind, those they are surest of

    // Is nothing between the two places? `watcher` and `who` are in no way of the view. It is asked by several threads at once.
    using IsClear = std::function<bool(const Place& from, const Place& to, std::uint32_t watcher, std::uint32_t who)>;

    explicit Senses(const SenseRules& rules = {}) : rules_(rules) {}

    // One step. The watchers keep their numbers from step to step; new ones come at the end. The same on any number of threads.
    void step(std::span<const Watcher> watchers, std::span<const Visible> all, std::span<const NoiseHeard> noises, float seconds, Jobs& jobs, const IsClear& is_clear);

    // The surest first. Who has not lived through a step yet knows nobody.
    std::span<const Noticed> of(std::size_t watcher) const {
        return watcher < minds_.size() ? std::span(minds_[watcher].known).first(minds_[watcher].count) : std::span<const Noticed>{};
    }
    void forget(std::size_t watcher) {  // for a new one in the place of another
        if (watcher < minds_.size()) {
            minds_[watcher].count = 0;
        }
    }
    std::size_t asked() const { return asked_; }                    // rays in the last step

private:
    struct Mind {  // all of one in one piece of memory
        std::array<Noticed, kMost> known{};
        std::uint32_t count = 0, asked = 0;
    };
    void look(std::size_t i, const Watcher& me, std::span<const Visible> all, float seconds, const IsClear& is_clear);
    void listen(std::size_t i, const Watcher& me, std::span<const NoiseHeard> noises, const IsClear& is_clear);
    void grow_older(Mind& mind, float seconds) const;
    static void put_in_order(Mind& mind);
    static Noticed* find(Mind& mind, std::uint32_t who);
    static Noticed* find_or_add(Mind& mind, std::uint32_t who, float sure);

    SenseRules rules_;
    Squares squares_;
    std::vector<Mind> minds_;
    std::uint32_t steps_ = 0;
    std::size_t asked_ = 0;
};

}  // namespace engine
