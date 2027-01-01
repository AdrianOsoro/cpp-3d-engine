#include "engine/tools/play/numbers.hpp"

#include <format>
#include <iterator>

namespace tools {

using namespace engine;

void write_numbers(std::string& out, const PictureNumbers& drawn, const LoadState& state, FrameTimes times, const LiveNumbers& live, Place eye, Enlarge enlarge, double share, bool automatic) {
    out.clear();
    std::format_to(std::back_inserter(out), "{:.0f} frames a second, slow ones {:.1f} ms, slowest {:.0f} ms\n{:.2f} million triangles in {} sections, {} draw calls\n{:.0f} {:.0f} {:.0f}   {:.0f} MB of world, {:.0f} MB on the card for the meshes of the land",
                                  times.average > 0 ? 1 / times.average : 0, times.slow * 1000, times.worst * 1000, static_cast<double>(drawn.triangles) / 1e6, drawn.sections, drawn.calls, eye.x, eye.y, eye.z,
                                  static_cast<double>(state.memory) / 1e6, static_cast<double>(drawn.reserved_bytes) / 1e6);
    if (drawn.shadow_bytes > 0) {
        std::format_to(std::back_inserter(out), ", {:.0f} MB for shadow maps", static_cast<double>(drawn.shadow_bytes) / 1e6);
    }
    std::format_to(std::back_inserter(out), "\n{:.0f} MB in all, threads {:.0f} % busy", static_cast<double>(live.memory()) / 1e6, live.busy() * 100);
    std::format_to(std::back_inserter(out), "\nland: {} columns of {} regions, {} on their way, {} wait for the card, {} missing, {} too coarse, {} given up", state.columns, state.regions, state.under_way, state.waiting,
                   state.gaps, state.late, state.given_up);
    std::format_to(std::back_inserter(out), "\nthe card is done {:.1f} ms after a picture is handed in", drawn.seconds_until_done * 1000);
    std::format_to(std::back_inserter(out), "\n{} x {} pixels, {:.0f} %{}", drawn.scene_width, drawn.scene_height, share * 100, automatic ? ", automatic" : "");
    if (share < 1) {
        std::format_to(std::back_inserter(out), ", enlarged to {} x {} by {}", drawn.width, drawn.height, enlarge == Enlarge::fsr1 ? "FSR 1" : "mixing");
    }
}

}  // namespace tools
