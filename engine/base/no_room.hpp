// What keep() throws wherever something large is kept for pictures: by a Painter, a Renderer or a CellStore.
#pragma once

#include <stdexcept>

namespace engine {

// There is no memory left for another one. All that is held already stays good, so whoever draws the world can do with less detail.
struct NoRoom : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace engine
