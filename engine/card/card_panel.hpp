// A panel as run() needs it: knobs for the tool, an overlay for the card. engine/panel has one.
#pragma once

#include "engine/card/overlay.hpp"
#include "engine/platform/knobs.hpp"

namespace engine {

class CardPanel : public Panel, public Overlay {};

}  // namespace engine
