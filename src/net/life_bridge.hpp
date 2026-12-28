// Client for the part of the plugin that keeps vehicles, people and animals. See "Moving things" in PROTOCOL.md.
#pragma once

#include <span>
#include <utility>

#include "life/orders.hpp"
#include "net/bridge.hpp"
#include "play/orders.hpp"

struct ServerStatus {
    std::uint32_t ticks;
    std::chrono::microseconds average_tick, slowest_tick;  // since the last time it was asked
    std::uint32_t things, entities;
};

// The payloads, on their own so tests can look at their bytes.
namespace life_wire {
wire::Writer model(std::uint16_t index, const Model& model);
wire::Writer spawn_models(std::span<const SpawnModel> models);
wire::Writer spawn_mobs(std::span<const SpawnMob> mobs);
wire::Writer move(std::span<const Step> steps, int ticks);
wire::Writer walk(std::span<const Walk> walks);
wire::Writer ids(std::span<const ThingId> ids);
wire::Writer questions(std::span<const GroundQuestion> questions);  // all with the same reach
std::vector<Viewer> read_viewers(const wire::Bytes& payload);
std::vector<Ground> read_grounds(const wire::Bytes& payload, std::size_t count);
std::vector<Whereabouts> read_places(const wire::Bytes& payload, std::size_t count);
std::vector<bool> read_done(const wire::Bytes& payload, std::size_t count);
}  // namespace life_wire

class LifeBridge {
public:
    LifeBridge() : bridge_(port_from_environment("MC_LIFE_PORT", default_life_port)) {}

    void define_models(std::span<const Model> models);
    // Sends everything at once and waits for all the answers: one or two server ticks. Movement on the players'
    // screens takes `glide_ticks`.
    Answers carry_out(const Orders& orders, int glide_ticks);
    // The same for what players do; `play` is sent together with `orders`, or alone between two steps.
    std::pair<Answers, play::PlayNews> carry_out(const Orders& orders, int glide_ticks, const play::PlayOrders& play, int play_glide_ticks);
    play::PlayNews carry_out(const play::PlayOrders& play, int glide_ticks);
    ServerStatus status();

private:
    Bridge bridge_;
};
