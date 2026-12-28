// Clothes for those whom one meets in a street of the real map.
#pragma once

#include <string_view>

#include "life/cast.hpp"
#include "life/part.hpp"

enum class Dress : std::uint8_t { plain, keeper, barista, waiter, cook, busker, police, cleaner };
Being dressed_as(Dress dress, Rng& rng, std::string_view in_hand = {});
Being some_dog(Rng& rng);

// Nobody sees this place, nor anything within so many blocks of it.
bool out_of_sight(const Scene& scene, const Spot& at, double reach);

// A vehicle, or its trailer, is where somebody would stand here.
bool among_vehicles(const Scene& scene, const Spot& at);
