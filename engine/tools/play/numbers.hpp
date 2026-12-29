// The numbers in the corner of the screen, with F3.
#pragma once

#include <string>

#include "engine/base/maths.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/view/world_loader.hpp"

namespace tools {

// `share` of the pixels each way, chosen by the time of a frame if it is `automatic`
std::string numbers_of(const engine::CardPainter& painter, const engine::LoadState& state, engine::FrameTimes times, engine::Place eye, engine::Enlarge enlarge, double share, bool automatic);

}  // namespace tools
