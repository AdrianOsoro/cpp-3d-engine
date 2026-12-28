// The heights that a region of the real Victoria gets, on made-up tiles.
#include "real/span.hpp"

#include <limits>
#include <stdexcept>

#include "check.hpp"

namespace {

real::Tile tile_of(float lowest, float highest) {
    real::Tile tile;
    tile.land.assign(static_cast<std::size_t>(real::kTileSide) * real::kTileSide, lowest);
    tile.land.back() = highest;
    return tile;
}

void holds(const real::Tile& tile, float lowest, float highest) {
    const real::Span span = real::span_of(tile);
    CHECK(span.bottom % 16 == 0 && span.top % 16 == 0);
    CHECK(span.bottom - 16 >= real::kWorldBottom && span.top <= real::kWorldTop);  // the marks lie one section lower
    CHECK(static_cast<float>(span.bottom) < lowest + real::kSea && static_cast<float>(span.top) > highest + real::kSea);
    World world(0, 0, span.bottom, span.top);  // takes it as it is
    CHECK(world.top() == span.top);
}

}  // namespace

int main() {
    // The city: Australia 108 on ground of about 10 m.
    real::Tile city = tile_of(0, 30);
    city.buildings.emplace_back().height = 317;
    holds(city, 0, 10 + 317);
    // Flat farmland takes no more than it needs, and neither does the slope of a mountain.
    const real::Span farm = real::span_of(tile_of(100, 110));
    CHECK(farm.top - farm.bottom <= 160);
    const real::Span slope = real::span_of(tile_of(1200, 1500));
    CHECK(slope.bottom > 1000 && slope.top - slope.bottom <= 448);
    // The bay: the sea's surface belongs to it although all its land lies deep below.
    holds(tile_of(-24, -20), -24, 0);
    // A tall tree counts as well.
    real::Tile forest = tile_of(300, 310);
    forest.spots.emplace_back().size = 90;
    holds(forest, 300, 310 + 90);
    // Mount Bogong, the highest of all.
    holds(tile_of(1700, 1986), 1700, 1986 + 24);
    // What the world cannot hold is refused, and so is broken data.
    CHECK(throws<std::out_of_range>([] { real::span_of(tile_of(1900, 2100)); }));
    CHECK(throws<std::out_of_range>([] { real::span_of(tile_of(-500, 0)); }));
    CHECK(throws<std::invalid_argument>([] { real::span_of(real::Tile{}); }));
    CHECK(throws<std::invalid_argument>([] { real::span_of(tile_of(0, std::numeric_limits<float>::quiet_NaN())); }));
}
