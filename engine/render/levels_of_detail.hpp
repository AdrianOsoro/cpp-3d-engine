// Simpler levels of a whole model, as its file keeps them: made once by engine_convert, since a large car takes half a minute.
#pragma once

#include <span>
#include <vector>

#include "engine/view/shape.hpp"
#include "engine/view/shape_file.hpp"
#include "engine/view/shape_levels.hpp"

namespace engine {

class Jobs;

// What SimplerRules::shine should be for a surface: as much as a clear picture is mirrored in it. Nothing for what is as rough as a tyre, 1.5 for the varnish of a car, for glass and for chrome.
float shine_of(const ShapeMaterial& material);

// Whether one sees in which order its triangles are drawn: through glass, what comes later lies over what came before.
bool order_is_seen(const ShapeMaterial& material);

struct PartOfThing {
    const Shape* shape = nullptr;
    float shine = 0;           // see shine_of()
    bool keeps_order = false;  // its triangles stay in the order in which they are, see order_is_seen(); all others go in the one that costs a card the least
};
// Of a thing of several shapes, one ShapeLevels for each of them, all with the same errors. None have any if it does not pay.
std::vector<ShapeLevels> levels_of(std::span<const PartOfThing> parts, Jobs* jobs = nullptr);

// Puts them into all parts of a model that has none.
void add_levels(ShapeModel& model, Jobs& jobs);

// Puts the triangles of each part in the order that costs a card the least, see cache_order.hpp: a fifth to a third fewer corners to work out. Each piece of a part keeps its own, and corners stay where
// they are. Glass is left as it is, for there the order is seen.
void order_triangles(ShapeModel& model);

}  // namespace engine
