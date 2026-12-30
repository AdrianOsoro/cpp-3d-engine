// What the files of World share: world.cpp, which moves the bodies, and world_contacts.cpp, which finds where they touch.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "engine/base/jobs.hpp"
#include "engine/base/maths.hpp"

namespace engine::rigid {

inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }

// Calls work(i) for each i below count, `at_once` of them for each time that a thread asks for more.
template <typename Work>
void share_out(Jobs* jobs, std::size_t count, std::size_t at_once, const Work& work) {
    const auto some = [&](std::size_t k) {
        for (std::size_t i = k * at_once; i < std::min(count, (k + 1) * at_once); ++i) {
            work(i);
        }
    };
    const std::size_t many = (count + at_once - 1) / at_once;
    if (jobs != nullptr && many > 1) {
        jobs->for_each(many, some);
    } else {
        for (std::size_t k = 0; k < many; ++k) {
            some(k);
        }
    }
}

}  // namespace engine::rigid
