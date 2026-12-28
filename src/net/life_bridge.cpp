#include "net/life_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace {

constexpr std::size_t most_items = 1024;  // in one message, set by the plugin

void put(wire::Writer& out, const Spot& at) {
    out.f64(at.x);
    out.f64(at.y);
    out.f64(at.z);
}

Spot read_spot(wire::Reader& in) {
    const double x = in.f64();
    const double y = in.f64();
    return {x, y, in.f64()};
}

template <typename Choice>
Choice read_choice(wire::Reader& in, Choice last) {
    const std::uint8_t value = in.u8();
    if (value > std::to_underlying(last)) {
        throw wire::FormatError("a value that this program does not know");
    }
    return static_cast<Choice>(value);
}

template <typename Item, typename Put>
wire::Writer list(std::span<const Item> items, Put put_item) {
    wire::Writer out;
    out.u16(static_cast<std::uint16_t>(items.size()));
    for (const Item& item : items) {
        put_item(out, item);
    }
    return out;
}

// Splits a list into messages, and remembers which answers to wait for.
struct Batch {
    std::uint32_t request;
    std::size_t count;
};

template <typename Item, typename Encode>
std::vector<Batch> send(Bridge& bridge, wire::Type type, const std::vector<Item>& items, std::size_t at_once, Encode encode) {
    std::vector<Batch> sent;
    for (std::size_t first = 0; first < items.size(); first += at_once) {
        const auto part = std::span(items).subspan(first, std::min(at_once, items.size() - first));
        sent.push_back({bridge.queue(type, encode(part)), part.size()});
    }
    return sent;
}

template <typename Result, typename Decode>
void collect(Bridge& bridge, const std::vector<Batch>& sent, std::vector<Result>& out, Decode decode) {
    for (const Batch& batch : sent) {
        const auto part = decode(bridge.answer_to(batch.request), batch.count);
        out.insert(out.end(), part.begin(), part.end());
    }
}

}  // namespace

namespace life_wire {

wire::Writer model(std::uint16_t index, const Model& model) {
    wire::Writer out;
    out.u16(index);
    out.u8(static_cast<std::uint8_t>(model.parts.size()));
    for (const ModelPart& p : model.parts) {
        out.string("minecraft:" + p.block);
        for (const float value : {p.x, p.y, p.z, p.width, p.height, p.length, p.qx, p.qy, p.qz, p.qw}) {
            out.f32(value);
        }
    }
    return out;
}

wire::Writer spawn_models(std::span<const SpawnModel> models) {
    return list(models, [](wire::Writer& out, const SpawnModel& m) {
        out.u32(m.id);
        out.u16(m.model);
        put(out, m.at);
        out.f32(m.yaw);
        out.f32(m.pitch);
    });
}

wire::Writer spawn_mobs(std::span<const SpawnMob> mobs) {
    return list(mobs, [](wire::Writer& out, const SpawnMob& m) {
        out.u32(m.id);
        out.string("minecraft:" + m.type);
        out.u8(std::to_underlying(m.mind));
        out.string(m.options);
        put(out, m.at);
        out.f32(m.yaw);
    });
}

wire::Writer spawn_items(std::span<const SpawnItem> items) {
    return list(items, [](wire::Writer& out, const SpawnItem& i) {
        out.u32(i.id);
        out.string("minecraft:" + i.item);
        put(out, i.at);
        out.f32(i.yaw);
        out.f32(i.pitch);
        out.f32(i.scale);
    });
}

wire::Writer acts(std::span<const Act> acts) {
    return list(acts, [](wire::Writer& out, const Act& a) {
        out.u32(a.id);
        out.u8(std::to_underlying(a.gesture));
    });
}

wire::Writer effects(std::span<const Effect> effects) {
    return list(effects, [](wire::Writer& out, const Effect& e) {
        out.u8(std::to_underlying(e.kind));
        put(out, e.at);
        out.f32(e.pitch);
    });
}

wire::Writer move(std::span<const Step> steps, int ticks) {
    wire::Writer out;
    out.u8(static_cast<std::uint8_t>(ticks));
    out.u16(static_cast<std::uint16_t>(steps.size()));
    for (const Step& s : steps) {
        out.u32(s.id);
        put(out, s.to);
        out.f32(s.yaw);
        out.f32(s.pitch);
    }
    return out;
}

wire::Writer walk(std::span<const Walk> walks) {
    return list(walks, [](wire::Writer& out, const Walk& w) {
        out.u32(w.id);
        put(out, w.to);
        out.f32(w.speed);
    });
}

wire::Writer ids(std::span<const ThingId> ids) {
    return list(ids, [](wire::Writer& out, ThingId id) { out.u32(id); });
}

wire::Writer questions(std::span<const GroundQuestion> questions) {
    wire::Writer out;
    out.u8(static_cast<std::uint8_t>(questions.empty() ? 0 : questions.front().reach));
    out.u16(static_cast<std::uint16_t>(questions.size()));
    for (const GroundQuestion& q : questions) {
        out.vec3({q.x, q.y, q.z});
    }
    return out;
}

std::vector<Viewer> read_viewers(const wire::Bytes& payload) {
    wire::Reader in(payload);
    std::vector<Viewer> viewers;
    // Grows as they are read: the count alone must not decide how much memory is taken.
    for (int left = in.u16(); left > 0; --left) {
        Viewer& v = viewers.emplace_back();
        v.name = in.string();
        v.at = read_spot(in);
        v.yaw = in.f32();
        v.pitch = in.f32();
    }
    return viewers;
}

std::vector<Ground> read_grounds(const wire::Bytes& payload, std::size_t count) {
    wire::Reader in(payload);
    std::vector<Ground> grounds(count);
    for (Ground& g : grounds) {
        g.kind = read_choice(in, GroundKind::not_loaded);
        g.height = in.f32();
        g.depth = in.u8();
        g.open_sky = in.u8() != 0;
        g.block = in.string();
    }
    return grounds;
}

std::vector<Whereabouts> read_places(const wire::Bytes& payload, std::size_t count) {
    wire::Reader in(payload);
    std::vector<Whereabouts> places(count);
    for (Whereabouts& place : places) {
        place.presence = read_choice(in, Presence::walking);
        place.at = read_spot(in);
    }
    return places;
}

std::vector<bool> read_done(const wire::Bytes& payload, std::size_t count) {
    wire::Reader in(payload);
    std::vector<bool> done(count);
    for (std::size_t i = 0; i < count; ++i) {
        done[i] = in.u8() != 0;
    }
    return done;
}

}  // namespace life_wire

void LifeBridge::define_models(std::span<const Model> models) {
    for (std::size_t i = 0; i < models.size(); ++i) {
        const auto request = bridge_.queue(wire::Type::define_model, life_wire::model(static_cast<std::uint16_t>(i), models[i]));
        bridge_.answer_to(request);
    }
}

Answers LifeBridge::carry_out(const Orders& orders, int glide_ticks) {
    // Mobs are longer than the rest, and may not overfill a message.
    constexpr std::size_t mobs_at_once = 128;
    // Questions with the same reach go together, in the order they were asked.
    std::vector<Batch> asked;
    for (std::size_t first = 0; first < orders.questions.size();) {
        std::size_t end = first;
        while (end < orders.questions.size() && end - first < most_items && orders.questions[end].reach == orders.questions[first].reach) {
            ++end;
        }
        const auto part = std::span(orders.questions).subspan(first, end - first);
        asked.push_back({bridge_.queue(wire::Type::get_ground, life_wire::questions(part)), part.size()});
        first = end;
    }
    const auto removed = send(bridge_, wire::Type::remove, orders.remove, most_items, life_wire::ids);
    const auto models = send(bridge_, wire::Type::spawn_models, orders.models, most_items, life_wire::spawn_models);
    const auto mobs = send(bridge_, wire::Type::spawn_mobs, orders.mobs, mobs_at_once, life_wire::spawn_mobs);
    const auto steps = send(bridge_, wire::Type::move, orders.steps, most_items, [&](std::span<const Step> part) { return life_wire::move(part, glide_ticks); });
    const auto walks = send(bridge_, wire::Type::walk_mobs, orders.walks, most_items, life_wire::walk);
    const auto where = send(bridge_, wire::Type::get_places, orders.where, most_items, life_wire::ids);
    const auto items = send(bridge_, wire::Type::spawn_items, orders.items, most_items, life_wire::spawn_items);
    const auto acts = send(bridge_, wire::Type::act, orders.acts, most_items, life_wire::acts);
    const auto effects = send(bridge_, wire::Type::effect, orders.effects, most_items, life_wire::effects);
    const auto clock = bridge_.queue(wire::Type::get_clock, {});
    const auto players = bridge_.queue(wire::Type::list_players, {});

    Answers answers;
    collect(bridge_, asked, answers.grounds, life_wire::read_grounds);
    for (const Batch& batch : removed) {
        bridge_.answer_to(batch.request);
    }
    collect(bridge_, models, answers.models, life_wire::read_done);
    collect(bridge_, mobs, answers.mobs, life_wire::read_done);
    collect(bridge_, steps, answers.steps, life_wire::read_done);
    collect(bridge_, walks, answers.walks, life_wire::read_done);
    collect(bridge_, where, answers.places, life_wire::read_places);
    collect(bridge_, items, answers.items, life_wire::read_done);
    for (const auto* batches : {&acts, &effects}) {
        for (const Batch& batch : *batches) {
            bridge_.answer_to(batch.request);
        }
    }
    const wire::Bytes time = bridge_.answer_to(clock);
    wire::Reader in(time);
    constexpr double kTicksInHour = 1000, kDawn = 6;
    answers.hour = std::fmod(in.u32() / kTicksInHour + kDawn, 24);
    answers.raining = in.u8() != 0;
    answers.viewers = life_wire::read_viewers(bridge_.answer_to(players));
    return answers;
}

ServerStatus LifeBridge::status() {
    const wire::Bytes answer = bridge_.answer_to(bridge_.queue(wire::Type::get_status, {}));
    wire::Reader in(answer);
    ServerStatus status{};
    status.ticks = in.u32();
    status.average_tick = std::chrono::microseconds(in.u32());
    status.slowest_tick = std::chrono::microseconds(in.u32());
    status.things = in.u32();
    status.entities = in.u32();
    return status;
}
