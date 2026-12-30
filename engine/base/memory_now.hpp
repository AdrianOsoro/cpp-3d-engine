// How much memory the program has now.
#pragma once

#include <cstddef>

namespace engine {

std::size_t memory_now();  // bytes that the system keeps for it, without what lies on the graphics card. 0 if it does not say

}  // namespace engine
