// What both files of SoftBody ask of a plan.
#pragma once

#include <stdexcept>

namespace engine::rigid {

inline void must(bool fine, const char* why) {
    if (!fine) {
        throw std::invalid_argument(why);
    }
}

}  // namespace engine::rigid
