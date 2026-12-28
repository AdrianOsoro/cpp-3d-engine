// The list of block states a build uses. Cells store an index into it instead of a string.
#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using BlockId = std::uint16_t;

inline constexpr BlockId air = 0;
// Marks a cell the build leaves as it is in the world.
inline constexpr BlockId untouched = 0xffff;

class Palette {
public:
    Palette() { add("minecraft:air"); }

    // Returns the existing index if this state was added before.
    BlockId add(std::string_view state) {
        const auto [entry, added] = ids_.try_emplace(std::string(state), static_cast<BlockId>(states_.size()));
        if (added) {
            if (states_.size() == untouched) {
                throw std::length_error("too many block states in the palette");
            }
            states_.emplace_back(state);
        }
        return entry->second;
    }

    std::span<const std::string> states() const { return states_; }

private:
    std::vector<std::string> states_;
    std::unordered_map<std::string, BlockId> ids_;
};
