// What people wear on their heads and carry: made for each figure by measuring it, and hung on its bones like its clothes.
#pragma once

#include <array>
#include <cstdint>

#include "engine/view/shape.hpp"
#include "engine/view/shape_file.hpp"

namespace street {

enum class Carried : std::uint8_t { cap, beanie, backpack, tote, phone, cup, kinds };
inline constexpr std::size_t kCarriedKinds = static_cast<std::size_t>(Carried::kinds);

// `figure` as it was modelled: its arms held out to the sides, its front to -z. Throws std::invalid_argument if it lacks a bone that this hangs on.
engine::Shape carried_by(const engine::ShapeModel& figure, Carried what);

}  // namespace street
