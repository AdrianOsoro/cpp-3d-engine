// The panel with knobs for developers' tools, made with Dear ImGui (panel/imgui, MIT licence). Only this folder knows ImGui. A program gets
// it by linking engine_panel and putting open_panel into AppRules::panel; a finished game does neither, and has nothing of it.
#pragma once

#include <memory>

namespace engine {

class Card;
class CardPainter;
class CardPanel;
class SdlWindow;

// At most one at a time: ImGui keeps what it knows in one place for the whole program. It must end before the other three.
std::unique_ptr<CardPanel> open_panel(Card& card, CardPainter& painter, SdlWindow& window);

}  // namespace engine
