// The light that spreads from cell to cell (voxel/cell_light.hpp) for the land that a WorldLoader holds, in a box that goes with the eye.
// It is worked out in errands, and the painter gets it in small portions, larger ones until it has had everything once: no frame waits for it.
//
//   loader.update(eye, velocity);
//   light.update(eye);
//   loader.choose(camera, items);
#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/lit_cells.hpp"
#include "engine/view/world_loader.hpp"

namespace engine {

struct LandLightRules {
    int wide = 8;      // sections, a power of two
    int highest = 16;  // the same. The box is as high as the land, but no higher than this; what lies deeper then is lit as its lowest cells are
    Vec3 glow{0.38F, 0.31F, 0.22F};     // the light of a cell right beside the brightest lamp: between that of a white and of a yellow one. Little beside the sun, so rooms need an eye that adapts
    std::size_t sections_a_frame = 8;   // for the painter; each has 128 KB
};

class LandLight {
public:
    // All that is given here must live longer.
    LandLight(const WorldLoader& loader, Painter& painter, Errands& errands, const LandLightRules& rules = {});
    ~LandLight();
    LandLight(const LandLight&) = delete;
    LandLight& operator=(const LandLight&) = delete;

    // Once in each frame, after the loader's own update.
    void update(Place eye);
    // Whether the painter has all the light of the land as it is now. Right after update().
    bool settled() const { return settled_; }

private:
    struct Work;  // what an errand works on, and nobody else meanwhile
    struct Given {
        Int3 at;
        bool known = false;
        PackedSection cells;
    };
    bool take_result();
    bool same_land() const;
    void hand_on();
    Int3 box_for(Place eye);
    Given& given(Int3 section);

    const WorldLoader& loader_;
    Painter& painter_;
    Errands& errands_;
    LandLightRules rules_;
    std::shared_ptr<Work> work_;
    bool under_way_ = false, settled_ = false;
    bool fills_ = true;  // until all the land was there once, and the painter had its light
    int top_ = 0, bottom_ = 0;            // of all land seen so far, in sections
    int high_ = 0;                        // of the box
    Int3 low_{}, shown_low_{};            // of the box that was asked for last, and of the one that the painter has
    std::vector<Given> given_;            // for each place in the box
    std::size_t handed_on_ = 0;           // of the sections in the result
    std::vector<WorldLoader::NearRegion> regions_;  // empty between two updates
    // The cells that were looked at last. Changed cells are always new ones, so while these are the same there is nothing to compare.
    std::vector<std::weak_ptr<const LevelCells>> seen_;
    bool all_known_ = false;  // false: there is more to do, or the looks of some name were not there yet
};

}  // namespace engine
