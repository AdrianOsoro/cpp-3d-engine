#include "engine/tools/play/numbers.hpp"

#include <format>

namespace tools {

using namespace engine;

std::string numbers_of(const CardPainter& painter, const LoadState& state, FrameTimes times, Place eye, Enlarge enlarge, double share, bool automatic) {
    const CardNumbers& drawn = painter.numbers();
    std::string out = std::format("{:.0f} frames a second, slow ones {:.1f} ms, slowest {:.0f} ms\n{:.2f} million triangles in {} sections, {} draw calls\n{:.0f} {:.0f} {:.0f}   {:.0f} MB of world, {:.0f} MB on the card",
                                  times.average > 0 ? 1 / times.average : 0, times.slow * 1000, times.worst * 1000, static_cast<double>(drawn.triangles) / 1e6, drawn.sections, drawn.calls, eye.x, eye.y, eye.z,
                                  static_cast<double>(state.memory) / 1e6, static_cast<double>(drawn.reserved_bytes) / 1e6);
    out += std::format("\nthe card is done {:.1f} ms after a picture is handed in", painter.seconds_until_done() * 1000);
    out += std::format("\n{} x {} pixels, {:.0f} %{}", painter.scene_width(), painter.scene_height(), share * 100, automatic ? ", automatic" : "");
    if (share < 1) {
        out += std::format(", enlarged to {} x {} by {}", painter.width(), painter.height(), enlarge == Enlarge::fsr1 ? "FSR 1" : "mixing");
    }
    return out;
}

}  // namespace tools
