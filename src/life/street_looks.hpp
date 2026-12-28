// Clothes for those whom one meets in a street of the real map.
#pragma once

#include <string_view>

#include "life/cast.hpp"

enum class Dress : std::uint8_t { plain, keeper, barista, waiter, cook, busker, police, cleaner };
Being dressed_as(Dress dress, Rng& rng, std::string_view in_hand = {});
Being some_dog(Rng& rng);
