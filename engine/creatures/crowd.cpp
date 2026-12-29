#include "engine/creatures/crowd.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>

#include "engine/physics/walker.hpp"

namespace engine {

namespace {

struct Way {
    Grains flat, up;
};
// How far a body may go in a step, sideways and up or down: by its speed, by what it may gain in speed, and by an edge that it
// steps up.
Way way_of(const Body& body, float seconds) {
    const auto grains = [&](float speed) { return static_cast<Grains>(std::abs(speed) * seconds * static_cast<float>(kGrains)); };
    constexpr Grains kGain = grains_of(0.2);
    return {std::max(grains(body.velocity.x), grains(body.velocity.z)) + kGain, grains(body.velocity.y) + body.step + kGain};
}

Span3 round_about(Span3 box, const Way& way) {
    for (std::size_t i = 0; i < 3; ++i) {
        box.low[i] -= i == 1 ? way.up : way.flat;
        box.high[i] += i == 1 ? way.up : way.flat;
    }
    return box;
}

struct Gap {
    int axis = 0;
    int side = 1;     // where the other one is: 1 on the higher side
    Grains wide = 0;  // less than 0 if the two share space
};

// The widest one. Both of a pair find the same, seen from its own side.
Gap gap_between(const Span3& own, const Span3& other) {
    const auto along = [&](std::size_t i) {
        const Grains above = other.low[i] - own.high[i], below = own.low[i] - other.high[i];
        return above >= below ? Gap{static_cast<int>(i), 1, above} : Gap{static_cast<int>(i), -1, below};
    };
    Gap widest = along(0);
    for (const std::size_t i : {std::size_t{2}, std::size_t{1}}) {
        if (const Gap gap = along(i); gap.wide > widest.wide) {
            widest = gap;
        }
    }
    if (widest.wide < 0 && widest.axis == 1) {  // in each other: out sideways, for nobody should be lifted or sunk
        const Gap x = along(0), z = along(2);
        widest = z.wide > x.wide ? z : x;
    }
    return widest;
}

void narrow(Span3& room, const Span3& own, const Gap& gap, Grains share) {
    const auto i = static_cast<std::size_t>(gap.axis);
    if (gap.side > 0) {
        room.high[i] = std::min(room.high[i], own.high[i] + share);
    } else {
        room.low[i] = std::max(room.low[i], own.low[i] - share);
    }
}

}  // namespace

void Crowd::look(Things& things, Jobs& jobs, float seconds) {
    grid_.rebuild<Walker>(things, jobs);
    furthest_ = widest_ = 0;
    std::uint32_t slots = 0;
    std::mutex mutex;
    things.each_block<const Walker>(jobs, [&](std::size_t, std::span<const Thing> who, std::span<const Walker> walkers) {
        std::uint32_t most = 0;
        Grains furthest = 0, widest = 0;
        for (std::size_t i = 0; i < who.size(); ++i) {
            const Body& body = walkers[i].body;
            most = std::max(most, who[i].slot + 1);
            furthest = std::max(furthest, way_of(body, seconds).flat);
            widest = std::max<Grains>(widest, body.half_width);
        }
        const std::scoped_lock lock(mutex);
        slots = std::max(slots, most);
        furthest_ = std::max(furthest_, furthest);
        widest_ = std::max(widest_, widest);
    });
    boxes_.resize(slots);
    things.each_block<const Walker>(jobs, [&](std::size_t, std::span<const Thing> who, std::span<const Walker> walkers) {
        for (std::size_t i = 0; i < who.size(); ++i) {
            boxes_[who[i].slot] = walkers[i].body.box();
        }
    });
}

Elbow Crowd::elbow(const Body& body, Thing self, const Body* still, float seconds) const {
    const Span3 own = body.box();
    const Way way = way_of(body, seconds);
    Elbow out{.room = round_about(own, way)};
    Grains deepest = 0;
    const auto heed = [&](const Span3& other, bool moves, bool is_first) {
        Gap gap = gap_between(own, other);
        if (gap.wide >= 0) {
            narrow(out.room, own, gap, moves ? gap.wide / 2 : gap.wide);
            return;
        }
        if (own.low[0] + own.high[0] == other.low[0] + other.high[0] && own.low[2] + own.high[2] == other.low[2] + other.high[2]) {
            gap.side = is_first ? 1 : -1;  // exactly in one another: somebody has to go first
        }
        narrow(out.room, own, gap, 0);
        if (gap.wide < deepest) {
            deepest = gap.wide;
            out.axis = gap.axis;
            out.push = -gap.side;
        }
    };
    each_near(body, way.flat + furthest_, [&](Thing other, const Span3& box) {
        if (other != self) {
            heed(box, true, self.slot < other.slot);
        }
    });
    if (still != nullptr) {
        heed(still->box(), false, true);
    }
    return out;
}

Span3 Crowd::room(const Body& body, float seconds) const {
    const Span3 own = body.box();
    const Way way = way_of(body, seconds);
    Span3 out = round_about(own, way);
    each_near(body, way.flat, [&](Thing, const Span3& other) {
        if (const Gap gap = gap_between(own, other); gap.wide >= 0) {  // whoever stands in us is pushed out, and does not hold us
            narrow(out, own, gap, gap.wide);
        }
    });
    return out;
}

bool Crowd::is_free(const Span3& box) const {
    Body body;
    body.half_width = static_cast<std::int32_t>(std::max(box.high[0] - box.low[0], box.high[2] - box.low[2]) / 2 + 1);
    body.height = static_cast<std::int32_t>(box.high[1] - box.low[1]);
    body.at = {(box.low[0] + box.high[0]) / 2, box.low[1], (box.low[2] + box.high[2]) / 2};
    bool free = true;
    each_near(body, 0, [&](Thing, const Span3& other) { free = free && gap_between(box, other).wide >= 0; });
    return free;
}

}  // namespace engine
