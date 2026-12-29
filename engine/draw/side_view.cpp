#include "engine/draw/side_view.hpp"

#include <algorithm>

namespace engine {

namespace {

std::vector<FlatPart> seen_along(std::span<const Box> boxes, std::size_t across) {
    std::vector<FlatPart> out;
    for (const Box& box : boxes) {
        out.push_back({box.low[across], box.low[1], box.high[across], box.high[1]});
    }
    return out;
}

int covered(std::span<const FlatPart> parts) {  // sixteenths by sixteenths; where parts overlap it counts once
    int count = 0;
    for (int y = 0; y < kFine; ++y) {
        for (int x = 0; x < kFine; ++x) {
            count += std::ranges::any_of(parts, [&](const FlatPart& part) { return x >= part.left && x < part.right && y >= part.bottom && y < part.top; }) ? 1 : 0;
        }
    }
    return count;
}

}  // namespace

std::vector<FlatPart> side_view(std::span<const Box> boxes) {
    if (boxes.empty()) {
        return {FlatPart{}};
    }
    std::vector<FlatPart> along_x = seen_along(boxes, 2), along_z = seen_along(boxes, 0);
    return covered(along_x) * 2 < covered(along_z) ? along_z : along_x;
}

}  // namespace engine
