// A window onto one thing: all its data with a knob for each field, whatever game it is from. Nobody writes it for a kind of data; it comes out of what
// description.hpp knows about it.
//
//   panel->show("Thing", [&](Knobs& knobs) { show_thing(knobs, kinds, things, chosen); });
#pragma once

#include "engine/platform/knobs.hpp"
#include "engine/things/description.hpp"
#include "engine/things/things.hpp"

namespace engine {

// Each kind of data under its own heading. A field with limits becomes a slider, one without is pulled, and what names another thing is only told; so is
// what follows from other data, for the next step would overwrite it. True if someone has changed something. Not in a system.
bool show_thing(Knobs& knobs, const Descriptions& kinds, Things& things, Thing thing);

}  // namespace engine
