#pragma once

#include "building/style.hpp"
#include "city/plan.hpp"
#include "core/noise.hpp"

// Builds one furnished house on a lot, splitting it into wings, floors, bays and features.
void build_house(World& world, const Lot& lot, const Style& style, Rng rng);

// Once every house stands: fills dead gaps between neighbours, so that nothing looks like a way through that is not one.
void close_gaps(World& world, const Lot& lot);
