// In which order panes and water are drawn: each is mixed with what lies behind it, so that has to be there first. One order for all kinds, from far to near.
//
// It is right unless two of them cut through each other. Glass and water of cells, and most water that is no cells, lie in boxes along the axes, and of two such
// boxes one can tell from the eye which may hide the other. Models and shapes turn as they like: whether they lie
// before a flat box or behind it is said by their middle.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/maths.hpp"

namespace engine {

enum class PaneKind : std::uint8_t { glass_of_cells, water_of_cells, water_surface, model, shape, outline };

struct PlacedPane {  // a thing with glass on it, in the list of its kind: `thing` of the group `shown`
    float distance;  // squared
    std::uint32_t shown, thing;
    Vec3 middle;  // of a ball round it, from the eye
    float radius;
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
    void add_thing(const Pane& pane);             // a model or a shape; those of each kind from far to near
    std::span<const Pane> order();                // from far to near. What follows one another in the list of its kind is one
    bool empty() const { return boxes_.empty() && things_.empty(); }

private:
    struct Placed {
        Pane pane;
        float distance;
        std::size_t after;  // so many of boxes_
    };
    std::vector<Pane> boxes_, all_, late_, groups_;
    std::vector<Placed> things_;
};

}  // namespace engine
