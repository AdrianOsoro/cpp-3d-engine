// The world's one list of names. A cell holds a number, and the number is a place in this list. Regions add their names as
// they come, and so does a game that needs something no region has yet, such as an open door. A name is never taken away and
// never gets another number.
#pragma once

#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "engine/voxel/section.hpp"

namespace engine {

// Any number of threads may use it at once.
class Names {
public:
    CellId number(std::string_view name);  // adds it at the end if it is new; throws std::length_error if there are too many
    std::string name(CellId number) const;  // empty if there is no such number
    std::size_t size() const;
    std::vector<std::string> all() const;

private:
    struct Hash {
        using is_transparent = void;
        std::size_t operator()(std::string_view text) const { return std::hash<std::string_view>{}(text); }
    };
    mutable std::mutex mutex_;
    std::vector<std::string> names_;
    std::unordered_map<std::string, CellId, Hash, std::equal_to<>> numbers_;
};

}  // namespace engine
