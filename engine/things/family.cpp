#include "engine/things/family.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <string>

namespace engine {

namespace {

constexpr std::uint32_t kNobody = 0xffffffff;
constexpr std::size_t kAtOnce = 512;  // children for one job
constexpr const char* kInARing = "things hang on each other in a ring: use hang(), which refuses that";

// Of what carries others.
float even_size(Things& things, Thing thing) {
    const Sized* const size = things.get<const Sized>(thing);
    if (size == nullptr) {
        return 1;
    }
    if (!is_even(*size)) {
        throw std::logic_error(std::string("a thing carries others, but ") + kSkewed);
    }
    return size->by.x;
}

}  // namespace

float carried_size(Things& things, Thing carrier) {
    float size = 1;
    for (std::size_t above = 0; things.alive(carrier); ++above) {
        if (above > things.size()) {
            throw std::logic_error(kInARing);
        }
        size *= even_size(things, carrier);
        const Hangs* const hangs = things.get<const Hangs>(carrier);
        carrier = hangs != nullptr ? hangs->on : Thing{};
    }
    return size;
}

Pose carried_pose(const Pose& parent, const Local& where, float larger) {
    Pose out = parent * Local{where.at * larger, where.turn};
    out.turn = evened(out.turn);
    return out;
}

bool hang(Things& things, Thing child, Thing on, const Local& where) {
    const Sized* const size = things.get<const Sized>(on);
    if (things.get<Pose>(on) == nullptr || things.get<Pose>(child) == nullptr || (size != nullptr && !is_even(*size))) {
        return false;
    }
    for (Thing up = on; things.alive(up);) {
        if (up == child) {
            return false;
        }
        const Hangs* const hangs = things.get<Hangs>(up);
        up = hangs != nullptr ? hangs->on : Thing{};
    }
    things.set(child, carried_pose(*things.get<Pose>(on), where, carried_size(things, on)));
    return things.set(child, Hangs{on, where});
}

bool hang_as_it_is(Things& things, Thing child, Thing on) {
    const Pose* const parent = things.get<Pose>(on);
    const Pose* const pose = things.get<Pose>(child);
    const Sized* const size = things.get<const Sized>(on);
    if (parent == nullptr || pose == nullptr || (size != nullptr && !is_even(*size))) {
        return false;
    }
    const Hangs* const old = things.get<const Hangs>(child);
    const float was = old != nullptr ? carried_size(things, old->on) : 1, is = carried_size(things, on);
    Local where = seen_from(*parent, *pose);
    where.at = where.at * (1 / is);
    if (!hang(things, child, on, where)) {
        return false;
    }
    if (was != is) {
        const Sized* const own = things.get<const Sized>(child);
        things.set(child, Sized{(own != nullptr ? own->by : Vec3{1, 1, 1}) * (was / is)});
    }
    return true;
}

void Family::follow(Things& things, Jobs& jobs) {
    // Who has lost its parent lets go; that moves data in the store, so it comes before anybody keeps a pointer.
    things.each<const Hangs>([&](Later& later, Thing self, const Hangs& hangs) {
        if (things.get<Pose>(hangs.on) == nullptr) {
            later.take_away<Hangs>(self);
        }
    });
    children_.clear();
    of_slot_.assign(things.slots(), kNobody);
    things.each<const Hangs, Pose>([&](Thing self, const Hangs& hangs, Pose& pose) {
        of_slot_[self.slot] = static_cast<std::uint32_t>(children_.size());
        children_.push_back({self, &hangs, &pose, things.get<Pose>(hangs.on), 0, 1});
    });
    // How many hang above each. It is counted anew, because a parent may have been hung on another one since.
    const bool sizes = things.count<Sized>() > 0;
    std::uint32_t deepest = 0;
    for (std::uint32_t i = 0; i < children_.size(); ++i) {
        way_.clear();
        std::uint32_t at = i;
        while (at != kNobody && children_[at].depth == 0) {
            way_.push_back(at);
            if (way_.size() > children_.size()) {
                throw std::logic_error(kInARing);
            }
            at = of_slot_[children_[at].hangs->on.slot];
        }
        std::uint32_t depth = at == kNobody ? 0 : children_[at].depth;
        for (auto up = way_.rbegin(); up != way_.rend(); ++up) {
            Child& child = children_[*up];
            child.depth = ++depth;
            if (sizes) {
                const std::uint32_t parent = of_slot_[child.hangs->on.slot];
                child.larger = even_size(things, child.hangs->on) * (parent != kNobody ? children_[parent].larger : 1);
            }
        }
        deepest = std::max(deepest, depth);
    }
    from_.assign(deepest + 2, 0);
    for (const Child& child : children_) {
        ++from_[child.depth];
    }
    std::partial_sum(from_.begin(), from_.end(), from_.begin());
    by_depth_.resize(children_.size());  // from_ holds where each depth ends; filling from behind makes it where each begins
    for (std::size_t i = children_.size(); i-- > 0;) {
        by_depth_[--from_[children_[i].depth]] = children_[i];
    }
    for (std::uint32_t depth = 1; depth <= deepest; ++depth) {
        const std::size_t begin = from_[depth], end = from_[depth + 1];
        jobs.for_each((end - begin + kAtOnce - 1) / kAtOnce, [&](std::size_t part) {
            for (std::size_t i = begin + part * kAtOnce; i < std::min(end, begin + (part + 1) * kAtOnce); ++i) {
                const Child& child = by_depth_[i];
                *child.pose = carried_pose(*child.parent, child.hangs->where, child.larger);
            }
        });
    }
}

}  // namespace engine
