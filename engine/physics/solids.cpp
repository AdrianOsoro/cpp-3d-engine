#include "engine/physics/solids.hpp"

#include <stdexcept>

namespace engine {

SolidTable::SolidTable(std::span<const Look> looks, std::span<const Feel> feels) : kinds_(0x10000) {
    if (looks.size() != feels.size() || looks.size() >= kUnknown) {
        throw std::invalid_argument("each look needs one feel, and there must be fewer than 65535");
    }
    constexpr auto kWhole = static_cast<std::int32_t>(kGrains), kFineGrains = kWhole / kFine;
    boxes_.push_back({{0, 0, 0}, {kWhole, kWhole, kWhole}});  // the first box is the full cube, which most cells share
    for (std::size_t id = 0; id < looks.size(); ++id) {
        const Look& look = looks[id];
        if (look.empty) {
            kinds_[id] = {0, 0, Feel::passable};
            continue;
        }
        kinds_[id].feel = feels[id];
        if (look.boxes.empty()) {
            continue;
        }
        kinds_[id].first = static_cast<std::uint32_t>(boxes_.size());
        kinds_[id].count = static_cast<std::uint16_t>(look.boxes.size());
        for (const Box& box : look.boxes) {
            SolidBox& to = boxes_.emplace_back();
            for (std::size_t axis = 0; axis < 3; ++axis) {
                to.low[axis] = box.low[axis] * kFineGrains;
                to.high[axis] = box.high[axis] * kFineGrains;
            }
        }
    }
}

}  // namespace engine
