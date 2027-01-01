// A game without cells that draws: one shape, seen by the graphics card. It links engine_core, engine_render and engine_card_core and nothing else, all of them
// whole; so what one of them needs from elsewhere the linker misses, and what it brings along tests/no_cells.cmake sees. engine/README.md shows the same program.
#include <array>
#include <cstdint>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#ifdef WITH_CELLS  // the same program once more with a stranger, or nobody would know that the check sees one
#include "engine/voxel/looks.hpp"
#endif

using namespace engine;

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return 77;
    }
    keep_driver_loaded();
    CardRenderer renderer(*card);
    const MeshId round = renderer.keep(ball(32));
    const MaterialId red = renderer.keep(SurfaceMaterial{.surface = {.red = 0.8F, .green = 0.02F, .blue = 0.02F, .rough = 0.4F}});
    Snapshot snapshot;
    snapshot.add({.at = {0, 1, 0}, .mesh = round, .material = red});
    const View view{.camera = Camera::looking({0, 1, 4}, {0, 1, 0}, 50, 320, 200), .width = 320, .height = 200};
    renderer.draw(snapshot, std::array{view});

    const std::vector<std::uint8_t> picture = renderer.rgb(view.id);
    const std::uint8_t* const middle = &picture.at(3 * (100 * 320 + 160));
    const std::uint8_t* const corner = picture.data();
    std::println("{} {} {} in the middle, {} {} {} in the corner", middle[0], middle[1], middle[2], corner[0], corner[1], corner[2]);
    CHECK(middle[0] > 2 * middle[1] && middle[0] > 2 * middle[2]);  // the ball is red, and the sky beside it is not
    CHECK(corner[2] > corner[0]);
#ifdef WITH_CELLS
    CHECK(far_looks(std::vector<Look>(1)).size() == 1);
#endif
}
