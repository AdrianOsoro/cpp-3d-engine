// The plainest picture of whatever walks: a figure made of small cells, drawn by the painter just as it draws the land, only with
// cells of a decimetre and wherever the thing is. It turns in quarters and has no joints. For models with joints see moving.hpp.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/base/ints.hpp"
#include "engine/platform/screen.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"
#include "engine/view/camera.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/section.hpp"

namespace engine {

// Part of a figure, in its cells: x to its right, y up from its soles, z behind it, all from its middle. `high` is not included.
struct FigureBox {
    Int3 low, high;
};
// Someone who stands: two legs, a trunk, arms and a head with a nose, so that one sees which way it looks. 18 cells high.
std::span<const FigureBox> standing_figure();

class Figures {
public:
    static constexpr float kCell = 0.1F;  // metres

    // All in the look of one kind of cell.
    Figures(Painter& painter, const LookTable& looks, CellId kind, std::span<const FigureBox> boxes);
    ~Figures();
    Figures(const Figures&) = delete;
    Figures& operator=(const Figures&) = delete;

    // Adds all things in view that have a Pose, a Before and this other kind of data. They are drawn on their way: `share` says how
    // far the picture lies between the last two steps. `throwing` gets those out of view as well, for their shadows may be in it.
    template <typename Kind>
    void add(Things& things, const Camera& camera, float share, double farthest, std::vector<DrawItem>& items, std::vector<DrawItem>* throwing = nullptr) const {
        things.each<const Pose, const Before, const Kind>([&](Thing thing, const Pose& now, const Before& before, const Kind&) { add(between(before.pose, now, share), camera, farthest, items, throwing, number_of(thing)); });
    }
    // `thing`: see DrawItem::thing.
    void add(const Pose& pose, const Camera& camera, double farthest, std::vector<DrawItem>& items, std::vector<DrawItem>* throwing = nullptr, std::uint64_t thing = 0) const;

private:
    Painter& painter_;
    std::array<MeshHandle, 4> facing_{};  // north, east, south, west
};

}  // namespace engine
