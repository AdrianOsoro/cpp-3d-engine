#include "net/senses_wire.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "life/census.hpp"

namespace {

constexpr std::size_t kMostItems = 1024;   // in one message, set by the plugin
constexpr std::size_t kSoundsAtOnce = 256; // names make them longer

void put(wire::Writer& out, const sense::Place& at) {
    out.f64(at.x);
    out.f64(at.y);
    out.f64(at.z);
}

void put_i64(wire::Writer& out, long long value) {
    const auto bits = static_cast<std::uint64_t>(value);
    out.u32(static_cast<std::uint32_t>(bits >> 32));
    out.u32(static_cast<std::uint32_t>(bits));
}

template <typename Item, typename Send>
void in_parts(const std::vector<Item>& items, std::size_t at_once, Send send) {
    for (std::size_t first = 0; first < items.size(); first += at_once) {
        send(std::span(items).subspan(first, std::min(at_once, items.size() - first)));
    }
}

// One message for each player, in the order they first appear.
template <typename Item, typename Send>
void by_player(const std::vector<Item>& items, Send send) {
    std::vector<std::pair<std::string, std::vector<Item>>> groups;
    for (const Item& item : items) {
        auto group = std::ranges::find(groups, item.player, &std::pair<std::string, std::vector<Item>>::first);
        if (group == groups.end()) {
            group = groups.insert(groups.end(), {item.player, {}});
        }
        group->second.push_back(item);
    }
    for (const auto& [player, own] : groups) {
        in_parts(own, kSoundsAtOnce, [&](std::span<const Item> part) { send(player, part); });
    }
}

}  // namespace

namespace senses_wire {

wire::Writer sounds(const std::string& player, std::span<const sense::Sound> sounds) {
    wire::Writer out;
    out.string(player);
    out.u16(static_cast<std::uint16_t>(sounds.size()));
    for (const sense::Sound& s : sounds) {
        out.string("minecraft:" + s.name);
        out.u8(std::to_underlying(s.slider));
        out.f32(s.volume);
        out.f32(s.pitch);
        put(out, s.at);
        out.u32(s.follows);
    }
    return out;
}

wire::Writer particles(const std::string& player, std::span<const sense::Particles> particles) {
    wire::Writer out;
    out.string(player);
    out.u16(static_cast<std::uint16_t>(particles.size()));
    for (const sense::Particles& p : particles) {
        out.string("minecraft:" + p.type);
        out.u16(static_cast<std::uint16_t>(p.count));
        put(out, p.at);
        for (const float value : {p.spread_x, p.spread_y, p.spread_z, p.speed}) {
            out.f32(value);
        }
        out.u32(p.colour);
        out.f32(p.size);
    }
    return out;
}

wire::Writer clock(const sense::Clock& clock) {
    wire::Writer out;
    put_i64(out, clock.time);
    out.f32(clock.rate);
    return out;
}

wire::Writer rain(std::span<const sense::Rain> rain) {
    wire::Writer out;
    out.u16(static_cast<std::uint16_t>(rain.size()));
    for (const sense::Rain& r : rain) {
        out.string(r.player);
        out.u8(std::to_underlying(r.shown));
    }
    return out;
}

wire::Writer bursts(std::span<const sense::Burst> bursts) {
    wire::Writer out;
    out.u16(static_cast<std::uint16_t>(bursts.size()));
    for (const sense::Burst& b : bursts) {
        put(out, b.at);
        out.u8(b.shape);
        out.u32(b.colour);
        out.u32(b.fade);
        out.u8(static_cast<std::uint8_t>((b.flicker ? 1 : 0) | (b.trail ? 2 : 0)));
    }
    return out;
}

wire::Writer places(std::span<const sense::Place> places) {
    wire::Writer out;
    out.u16(static_cast<std::uint16_t>(places.size()));
    for (const sense::Place& place : places) {
        put(out, place);
    }
    return out;
}

wire::Writer search(sense::ChunkKey chunk) {
    wire::Writer out;
    out.i32(chunk.first);
    out.i32(chunk.second);
    out.u8(static_cast<std::uint8_t>(census::sought.size()));
    for (const census::Sought& one : census::sought) {
        out.string(one.names);
        out.u8(std::to_underlying(one.where));
        out.u16(static_cast<std::uint16_t>(one.most));
    }
    return out;
}

wire::Writer look(const sense::Look& look) {
    wire::Writer out;
    out.string(look.player);
    out.string(look.block.empty() ? "" : "minecraft:" + look.block);
    out.u16(static_cast<std::uint16_t>(look.cells.size()));
    for (const sense::Cell& c : look.cells) {
        out.vec3({c.x, c.y, c.z});
    }
    return out;
}

wire::Writer shine(bool on, std::span<const std::uint32_t> ids) {
    wire::Writer out;
    out.u8(on ? 1 : 0);
    out.u16(static_cast<std::uint16_t>(ids.size()));
    for (const std::uint32_t id : ids) {
        out.u32(id);
    }
    return out;
}

sense::Found read_found(const wire::Bytes& payload, sense::ChunkKey chunk) {
    wire::Reader in(payload);
    sense::Found found{chunk, in.u8() != 0, {}};
    if (!found.loaded) {
        return found;
    }
    found.kinds.resize(census::sought.size());
    for (sense::Found::Kind& kind : found.kinds) {
        kind.total = in.u32();
        kind.cells.resize(in.u16());
        for (sense::Cell& cell : kind.cells) {
            const int within = in.u8();
            cell = {chunk.first * 16 + (within & 15), static_cast<std::int16_t>(in.u16()), chunk.second * 16 + (within >> 4)};
        }
    }
    return found;
}

}  // namespace senses_wire

void SensesBridge::send(Bridge& bridge, const sense::Orders& orders) {
    using wire::Type;
    plain_.clear();
    searches_.clear();
    clock_ = 0;
    const auto plain = [&](Type type, const wire::Writer& payload) { plain_.push_back(bridge.queue(type, payload)); };
    if (orders.clock) {
        clock_ = bridge.queue(Type::set_sky, senses_wire::clock(*orders.clock));
    }
    in_parts(orders.rain, kSoundsAtOnce, [&](std::span<const sense::Rain> part) { plain(Type::set_weather, senses_wire::rain(part)); });
    by_player(orders.sounds, [&](const std::string& player, std::span<const sense::Sound> part) { plain(Type::play_sounds, senses_wire::sounds(player, part)); });
    by_player(orders.particles, [&](const std::string& player, std::span<const sense::Particles> part) { plain(Type::show_particles, senses_wire::particles(player, part)); });
    in_parts(orders.bursts, kMostItems, [&](std::span<const sense::Burst> part) { plain(Type::burst_fireworks, senses_wire::bursts(part)); });
    in_parts(orders.lightning, kMostItems, [&](std::span<const sense::Place> part) { plain(Type::strike_lightning, senses_wire::places(part)); });
    for (const sense::Look& look : orders.looks) {
        plain(Type::show_blocks, senses_wire::look(look));
    }
    in_parts(orders.shine, kMostItems, [&](std::span<const std::uint32_t> part) { plain(Type::shine, senses_wire::shine(true, part)); });
    in_parts(orders.dim, kMostItems, [&](std::span<const std::uint32_t> part) { plain(Type::shine, senses_wire::shine(false, part)); });
    for (const sense::ChunkKey& chunk : orders.searches) {
        searches_.emplace_back(bridge.queue(Type::find_blocks, senses_wire::search(chunk)), chunk);
    }
}

sense::Answers SensesBridge::collect(Bridge& bridge) {
    sense::Answers answers;
    if (clock_ != 0) {
        const wire::Bytes answer = bridge.answer_to(clock_);
        answers.time = static_cast<long long>(wire::Reader(answer).u64());
    }
    for (const std::uint32_t request : plain_) {
        bridge.answer_to(request);
    }
    for (const auto& [request, chunk] : searches_) {
        answers.found.push_back(senses_wire::read_found(bridge.answer_to(request), chunk));
    }
    return answers;
}
