// All words that stand on signs in the street. They are the real ones, and every sign is drawn by our own program, in our own letters.
#pragma once

#include <string_view>

namespace street {

std::string_view sign(std::string_view key);  // throws if there is none

}  // namespace street
