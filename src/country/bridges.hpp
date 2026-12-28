// The big bridges: what holds each stretch up, and the arches, towers and cables themselves.
#pragma once

#include <cstdint>
#include <vector>

#include "country/roads.hpp"

inline constexpr int kDeck = 2;          // thickness of a bridge
inline constexpr int kTunnelHeight = 7;
// Above the road or the rails; trains need more because of their wires.
constexpr int tunnel_height_of(RoadKind kind) { return kind == RoadKind::rail ? 10 : kTunnelHeight; }

// beam: plain pillars. viaduct: round stone arches. arch: a steel arch over the deck. cables: towers with stays.
enum class BridgeStyle : std::uint8_t { beam, viaduct, arch, cables };

// One style for each point of the road; it only means something where the road is carried by a bridge.
std::vector<BridgeStyle> bridge_styles(const Atlas& atlas, const Highway& road);
void build_bridges(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers);
