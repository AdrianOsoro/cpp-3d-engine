// What follows in Minecraft's world when one block changes: the other half of a door, a torch whose wall is taken away, the arms
// of the fences beside it.
#pragma once

#include <memory>
#include <span>
#include <string>
#include <vector>

#include "engine/change/changes.hpp"

namespace replica {

// rules_of(names) works out everything once; a change is then followed without reading any text.
std::shared_ptr<const engine::CellRules> rules_of(std::span<const std::string> names);

// All that these can become in play; for WorldSource::may_become().
std::vector<std::string> forms_of_all(std::span<const std::string> names);

}  // namespace replica
