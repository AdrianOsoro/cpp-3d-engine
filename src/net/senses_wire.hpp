// The messages about sound, sight, weather and light: 0x40 to 0x48 in PROTOCOL.md.
#pragma once

#include <span>
#include <string>
#include <vector>

#include "life/senses.hpp"
#include "net/bridge.hpp"

// The payloads, on their own so tests can look at their bytes.
namespace senses_wire {
wire::Writer sounds(const std::string& player, std::span<const sense::Sound> sounds);
wire::Writer particles(const std::string& player, std::span<const sense::Particles> particles);
wire::Writer clock(const sense::Clock& clock);
wire::Writer rain(std::span<const sense::Rain> rain);
wire::Writer bursts(std::span<const sense::Burst> bursts);
wire::Writer places(std::span<const sense::Place> places);
wire::Writer search(sense::ChunkKey chunk);  // for everything in census.hpp
wire::Writer look(const sense::Look& look);
wire::Writer shine(bool on, std::span<const std::uint32_t> ids);
sense::Found read_found(const wire::Bytes& payload, sense::ChunkKey chunk);
}  // namespace senses_wire

// Sends all of it at once; the answers are collected later, together with those about moving things.
class SensesBridge {
public:
    void send(Bridge& bridge, const sense::Orders& orders);
    sense::Answers collect(Bridge& bridge);

private:
    std::vector<std::uint32_t> plain_;  // answers that say nothing we need
    std::vector<std::pair<std::uint32_t, sense::ChunkKey>> searches_;
    std::uint32_t clock_ = 0;           // 0 if it was not asked for
};
