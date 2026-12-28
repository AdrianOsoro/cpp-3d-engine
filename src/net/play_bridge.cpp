#include "net/play_bridge.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "net/life_bridge.hpp"

namespace {

void put(wire::Writer& out, const Spot& at) {
    out.f64(at.x);
    out.f64(at.y);
    out.f64(at.z);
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

// The plugin refuses longer texts, and one refusal would end the whole connection. Never cuts a character in two.
constexpr std::size_t kLongestText = 500;
std::string_view shortened(std::string_view text) {
    if (text.size() <= kLongestText) {
        return text;
    }
    std::size_t end = kLongestText;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) {
        --end;
    }
    return text.substr(0, end);
}

}  // namespace

namespace play_wire {

wire::Writer seatings(std::span<const play::Seating> seatings) {
    return list(seatings, [](wire::Writer& out, const play::Seating& s) {
        out.string(s.player);
        out.u32(s.on);
        put(out, s.refuge);
    });
}

wire::Writer set_downs(std::span<const SetDown> set_downs) {
    return list(set_downs, [](wire::Writer& out, const SetDown& s) {
        out.string(s.player);
        put(out, s.at);
        out.f32(s.yaw);
    });
}

wire::Writer words(std::span<const play::Words> words) {
    return list(words, [](wire::Writer& out, const play::Words& w) {
        out.string(w.player);
        out.u8(std::to_underlying(w.where));
        out.string(shortened(w.text));
    });
}

wire::Writer menu(const play::Menu& menu) {
    wire::Writer out;
    out.string(menu.player);
    out.u32(menu.number);
    out.string(shortened(menu.title));
    out.u16(static_cast<std::uint16_t>(menu.choices.size()));
    for (const play::Choice& c : menu.choices) {
        out.string(c.item);
        out.string(shortened(c.name));
        out.string(shortened(c.note));
    }
    return out;
}

wire::Writer exchanges(std::span<const play::Exchange> exchanges) {
    return list(exchanges, [](wire::Writer& out, const play::Exchange& e) {
        out.string(e.player);
        out.u8(e.gives ? 1 : 0);
        out.string(e.item);
        out.u8(static_cast<std::uint8_t>(e.count));
        out.string(shortened(e.label));
        out.string(shortened(e.tag));
    });
}

wire::Writer handles(std::span<const play::Handle> handles) {
    return list(handles, [](wire::Writer& out, const play::Handle& h) {
        out.u32(h.id);
        put(out, h.at);
        out.f32(h.width);
        out.f32(h.height);
    });
}

wire::Writer search(const play::Search& search) {
    wire::Writer out;
    out.vec3({search.x0, search.y0, search.z0});
    out.vec3({search.x1, search.y1, search.z1});
    out.u16(static_cast<std::uint16_t>(search.names.size()));
    for (const std::string& name : search.names) {
        out.string(name);
    }
    return out;
}

wire::Writer doors(std::span<const play::DoorOrder> doors) {
    return list(doors, [](wire::Writer& out, const play::DoorOrder& d) {
        out.vec3({d.x, d.y, d.z});
        out.u8(d.open ? 1 : 0);
    });
}

wire::Writer journey(const SetDown& journey) {
    wire::Writer out;
    out.string(journey.player);
    put(out, journey.at);
    out.f32(journey.yaw);
    return out;
}

void read_events(const wire::Bytes& payload, play::PlayNews& news) {
    constexpr std::uint8_t kLeftButton = 1, kSneaking = 2;
    wire::Reader in(payload);
    const auto count = in.u16();
    for (int i = 0; i < count; ++i) {
        play::PlayerEvent e{};
        const auto kind = in.u8();
        if (kind < std::to_underlying(play::Happening::joined) || kind > std::to_underlying(play::Happening::used)) {
            throw wire::FormatError("unknown kind of event");
        }
        e.what = static_cast<play::Happening>(kind);
        e.player = in.string();
        e.thing = in.u32();
        const auto flags = in.u8();
        if (e.what == play::Happening::sent) {
            e.arrived = flags != 0;
        } else {
            e.left_button = (flags & kLeftButton) != 0;
            e.sneaking = (flags & kSneaking) != 0;
        }
        for (int* at : {&e.x, &e.y, &e.z}) {
            *at = static_cast<std::int32_t>(in.u32());
        }
        e.text = in.string();
        news.events.push_back(std::move(e));
    }
    const auto riders = in.u16();
    for (int i = 0; i < riders; ++i) {
        play::Keys k;
        k.player = in.string();
        k.thing = in.u32();
        const auto bits = in.u8();
        int bit = 0;
        for (bool* key : {&k.forward, &k.back, &k.left, &k.right, &k.jump, &k.sneak, &k.sprint}) {
            *key = (bits >> bit++ & 1) != 0;
        }
        k.yaw = in.f32();
        k.pitch = in.f32();
        news.keys.push_back(std::move(k));
    }
    constexpr double kTicksInHour = 1000, kDawn = 6;
    news.hour = std::fmod(in.u32() / kTicksInHour + kDawn, 24);
    news.raining = in.u8() != 0;
}

std::vector<play::FoundBlock> read_found(const wire::Bytes& payload) {
    wire::Reader in(payload);
    std::vector<play::FoundBlock> found(in.u16());
    for (play::FoundBlock& f : found) {
        for (int* at : {&f.x, &f.y, &f.z}) {
            *at = static_cast<std::int32_t>(in.u32());
        }
        f.state = in.string();
    }
    return found;
}

}  // namespace play_wire

template <typename Item, typename Encode>
std::vector<PlayExchange::Batch> PlayExchange::send(wire::Type type, const std::vector<Item>& items, std::size_t at_once, Encode encode) {
    std::vector<Batch> sent;
    for (std::size_t first = 0; first < items.size(); first += at_once) {
        const auto part = std::span(items).subspan(first, std::min(at_once, items.size() - first));
        sent.push_back({bridge_.queue(type, encode(part)), part.size()});
    }
    return sent;
}

PlayExchange::PlayExchange(Bridge& bridge, const play::PlayOrders& orders, int glide_ticks) : bridge_(bridge) {
    // Items with texts are long, and may not overfill a message.
    constexpr std::size_t kMany = 512, kFew = 24;
    // Questions with the same reach go together, in the order they were asked.
    for (std::size_t first = 0; first < orders.questions.size();) {
        std::size_t end = first;
        while (end < orders.questions.size() && end - first < kMany && orders.questions[end].reach == orders.questions[first].reach) {
            ++end;
        }
        const auto part = std::span(orders.questions).subspan(first, end - first);
        questions_.push_back({bridge_.queue(wire::Type::get_ground, life_wire::questions(part)), part.size()});
        first = end;
    }
    for (const play::Search& s : orders.searches) {
        searches_.push_back({bridge_.queue(wire::Type::find_blocks, play_wire::search(s)), 1});
    }
    const auto also = [&](std::vector<Batch> sent) { others_.insert(others_.end(), sent.begin(), sent.end()); };
    also(send(wire::Type::set_down, orders.set_downs, kMany, play_wire::set_downs));
    also(send(wire::Type::remove, orders.remove, kMany, life_wire::ids));
    models_ = send(wire::Type::spawn_models, orders.models, kMany, life_wire::spawn_models);
    mobs_ = send(wire::Type::spawn_mobs, orders.mobs, kFew, life_wire::spawn_mobs);
    handles_ = send(wire::Type::spawn_handles, orders.handles, kMany, play_wire::handles);
    steps_ = send(wire::Type::move, orders.steps, kMany, [&](std::span<const Step> part) { return life_wire::move(part, glide_ticks); });
    seats_ = send(wire::Type::seat, orders.seats, kMany, play_wire::seatings);
    also(send(wire::Type::set_doors, orders.doors, kMany, play_wire::doors));
    exchanges_ = send(wire::Type::exchange, orders.exchanges, kFew, play_wire::exchanges);
    also(send(wire::Type::tell, orders.words, kFew, play_wire::words));
    for (const play::Menu& m : orders.menus) {
        menus_.push_back({bridge_.queue(wire::Type::show_menu, play_wire::menu(m)), 1});
    }
    for (const SetDown& j : orders.journeys) {
        journeys_.push_back({bridge_.queue(wire::Type::send_far, play_wire::journey(j)), 1});
    }
    events_ = bridge_.queue(wire::Type::get_events, {});
}

void PlayExchange::collect(const std::vector<Batch>& sent, std::vector<bool>& out) {
    for (const Batch& batch : sent) {
        const auto part = life_wire::read_done(bridge_.answer_to(batch.request), batch.count);
        out.insert(out.end(), part.begin(), part.end());
    }
}

play::PlayNews PlayExchange::receive() {
    play::PlayNews news;
    for (const Batch& batch : questions_) {
        const auto part = life_wire::read_grounds(bridge_.answer_to(batch.request), batch.count);
        news.grounds.insert(news.grounds.end(), part.begin(), part.end());
    }
    for (const Batch& batch : searches_) {
        news.found.push_back(play_wire::read_found(bridge_.answer_to(batch.request)));
    }
    for (const Batch& batch : others_) {
        bridge_.answer_to(batch.request);
    }
    collect(models_, news.models);
    collect(mobs_, news.mobs);
    collect(handles_, news.handles);
    collect(steps_, news.steps);
    collect(seats_, news.seats);
    collect(exchanges_, news.exchanges);
    collect(menus_, news.menus);
    collect(journeys_, news.journeys);
    play_wire::read_events(bridge_.answer_to(events_), news);
    return news;
}
