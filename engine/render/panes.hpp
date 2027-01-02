// In which order panes and water are drawn: each is mixed with what lies behind it, so that has to be there first. One order for all kinds, from far to near.
//
// It is right for cells and water unless two of them cut through each other, or
// several stand in a ring, each before the next. Glass and water of cells, and most water that is no cells, lie in boxes along the axes, and of two such
// boxes one can tell from the eye which may hide the other. Models and shapes turn as they like: whether they lie
// before a flat box or behind it is said by their middle, and of two beside each other the one with the nearer middle comes later, which may be wrong for long ones.
// But what lies in another thing, as a bottle in a tram or liquid in the bottle, comes after it while the eye is in there too, and before it seen from outside.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"

namespace engine {

enum class PaneKind : std::uint8_t { glass_of_cells, water_of_cells, water_surface, model, shape, outline };

// A thing's box in its own turn, as the way from the world into it: what comes out between -1 and 1 in all three lies within.
inline constexpr Placement kHoldsNothing{{0, 0, 0, 2, 0, 0, 0, 2, 0, 0, 0, 2}};
Placement into_box(const Placement& at, Vec3 low, Vec3 high);  // kHoldsNothing if it is flat
inline bool holds(const Placement& into, Vec3 at) {
    const Vec3 v = into.put(at);
    return v.x > -1 && v.x < 1 && v.y > -1 && v.y < 1 && v.z > -1 && v.z < 1;
}

struct PlacedPane {  // a thing with glass on it, in the list of its kind: `thing` of the group `shown`
    float distance;  // squared
    std::uint32_t shown, thing;
    Vec3 middle;  // of a ball round it, from the eye
    float radius;
    Placement into = kHoldsNothing;
};

struct Pane {
    Vec3 low, high;  // a box round it, from the eye
    PaneKind kind = PaneKind::glass_of_cells;
    bool is_thing() const { return kind >= PaneKind::model; }
    std::uint32_t block = 0;             // only of cells: which buffer they lie in
    std::uint32_t first = 0, count = 1;  // in the list of its kind
};

bool may_hide(const Pane& front, const Pane& behind);  // false as well if neither can hide the other

class PaneOrder {  // kept from picture to picture, for its memory
public:
    void clear();
    void sort_section(std::span<Pane> panes);  // glass and water of one section of cells, from far to near. At most 64
    void add_section(std::span<const Pane> panes);  // so sorted. The sections come from far to near
    void add_surface(const Pane& pane);           // after all sections
    void add_thing(const Pane& pane, const Placement& into = kHoldsNothing);  // a model or a shape; those of each kind from far to near
    std::span<const Pane> order();                                            // from far to near. What follows one another in the list of its kind is one
    bool empty() const { return boxes_.empty() && things_.empty(); }
    std::size_t asked() const { return asked_; }  // since clear(): how often add_surface() asked of two panes whether one may hide the other, beside one question for each

private:
    struct Placed {
        Pane pane;
        Placement into;
        float distance, size;
        std::size_t number;
        std::size_t deep = 0;   // twice the number of things round both it and the eye, and one more if it is itself round the eye
        std::size_t after = 0;  // so many of boxes_
        bool round_eye() const { return deep % 2 == 1; }
    };
    void sort_things();
    std::vector<Pane> boxes_, all_, late_, groups_, large_;
    std::vector<Placed> things_;
    struct At {  // the middle of a thing, along one axis
        float along;
        std::uint32_t thing;
    };
    struct Plane {  // of a flat box: across which axis it lies, and where. 3: it is not flat
        std::uint32_t axis;
        float at;
    };
    std::vector<Plane> planes_;  // of boxes_
    std::vector<std::size_t> holders_;
    std::vector<At> along_;
    std::size_t asked_ = 0;
};

}  // namespace engine
