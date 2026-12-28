// The messages about players, 0x30 to 0x39 in PROTOCOL.md.
#pragma once

#include <cstddef>
#include <span>

#include "net/bridge.hpp"
#include "play/orders.hpp"

namespace play_wire {
wire::Writer seatings(std::span<const play::Seating> seatings);
wire::Writer set_downs(std::span<const SetDown> set_downs);
wire::Writer words(std::span<const play::Words> words);
wire::Writer menu(const play::Menu& menu);
wire::Writer exchanges(std::span<const play::Exchange> exchanges);
wire::Writer handles(std::span<const play::Handle> handles);
wire::Writer search(const play::Search& search);
wire::Writer doors(std::span<const play::DoorOrder> doors);
wire::Writer journey(const SetDown& journey);
void read_events(const wire::Bytes& payload, play::PlayNews& news);
std::vector<play::FoundBlock> read_found(const wire::Bytes& payload);
}  // namespace play_wire

// Sends everything at once; the answers are read by receive(), after whatever else was queued in between.
class PlayExchange {
public:
    PlayExchange(Bridge& bridge, const play::PlayOrders& orders, int glide_ticks);
    play::PlayNews receive();

private:
    struct Batch {
        std::uint32_t request;
        std::size_t count;
    };
    template <typename Item, typename Encode>
    std::vector<Batch> send(wire::Type type, const std::vector<Item>& items, std::size_t at_once, Encode encode);
    void collect(const std::vector<Batch>& sent, std::vector<bool>& out);

    Bridge& bridge_;
    std::vector<Batch> questions_, searches_, models_, mobs_, handles_, steps_, seats_, exchanges_, menus_, journeys_, others_;
    std::uint32_t events_ = 0;
};
