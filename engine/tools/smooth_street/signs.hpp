// All words that stand on signs in the street. They are the real ones, and every sign is drawn by our own program, in our own letters.
#pragma once

#include <span>
#include <string_view>

namespace street {

std::string_view sign(std::string_view key);  // throws if there is none
// Made up, for the shops along the station and the posters between them.
std::span<const std::string_view> small_shops();
std::span<const std::string_view> posters();

}  // namespace street
