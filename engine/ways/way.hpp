// A way through the cells for someone on legs: finding it, seeing whether it still holds after the land has changed, and walking it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "engine/base/search.hpp"
#include "engine/physics/walker.hpp"
#include "engine/ways/cell_steps.hpp"

namespace engine {

struct WayPoint {
    Place at;
    StepKind how = StepKind::walk;  // to get here from the one before
};
struct Way {
    std::vector<WayPoint> points;  // the first is where it begins
    bool arrives = false;          // false: it leads as near as one gets, or as was found in time
    float costs = 0;               // metres, and what is disliked besides
    // Of a long way only the beginning is worked out, because the land may change before anybody gets further. From its end on another one leads
    // there (or as near as one gets), and costs about so much. Nothing: this is all.
    std::optional<float> goes_on;
};

// One search at a time. It may take many calls, and the land may change between them: then ask good_from() of what it found.
// It keeps its memory, so whoever searches often keeps one of these for each thread.
class WayFinder {
public:
    // False if there is no way because nobody can stand at `from`. If nobody can stand at `to`, it looks for the place nearest to it.
    bool begin(Ground& ground, const Legs& legs, Place from, Place to);
    SearchEnd go_on(Ground& ground, std::size_t places);
    Way way(Ground& ground) const;  // up to now
    std::size_t looked_at() const { return search_.looked_at(); }

private:
    using Cells = Search<Standing, StandingHash>;
    float guess(const Standing& at) const;

    Cells search_;
    Legs legs_;
    Standing to_;
    bool can_end_ = false;
    bool arrived_ = false;
};

// All at once: for tools, tests and short ways. In a game see way_requests.hpp.
Way find_way(Ground& ground, const Legs& legs, Place from, Place to, std::size_t most_places = 1 << 16);

// Whether one still gets from the point before to this one.
bool holds(Ground& ground, const Legs& legs, const Way& way, std::size_t point);
// The first point from `next` on for which that is not so, or points.size() if all is well.
std::size_t good_from(Ground& ground, const Legs& legs, const Way& way, std::size_t next = 1);

// Someone on such a way.
struct OnTheWay {
    std::size_t next = 1;   // the point it goes to
    float nearest = 1e9F;   // to that one, so far
    int no_nearer = 0;      // so many steps ago

    bool done(const Way& way) const { return next >= way.points.size(); }
    bool stuck() const { return no_nearer > 120; }  // for two seconds: something stands in the way
};
// What it has to wish in this step. Nothing at all when it is done.
Wishes wishes_along(const Way& way, OnTheWay& on, const Walker& walker);

}  // namespace engine
