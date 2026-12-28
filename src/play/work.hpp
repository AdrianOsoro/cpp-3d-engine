// Small jobs that earn coins: a parcel to deliver, a passenger to drive, litter to pick up, a harvest, fish. Nothing here
// changes a block of the world.
#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "core/noise.hpp"
#include "play/ledger.hpp"
#include "play/orders.hpp"
#include "play/scene.hpp"
#include "play/seats.hpp"

namespace play {

struct WorkModels {
    std::uint16_t parcel, litter;
};

class Work {
public:
    enum class Kind : std::uint8_t { parcel, fare, litter, harvest };

    Work(Seats& seats, Ledger& ledger, WorkModels models, std::uint64_t seed) : seats_(seats), ledger_(ledger), models_(models), rng_(stream_seed(seed, "work")) {}

    void show(const std::string& player, PlayOrders& orders);
    bool picked(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);
    void clicked_block(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);
    bool clicked_thing(const PlayerEvent& event, PlayOrders& orders);
    void caught(const PlayerEvent& event, PlayOrders& orders);
    // The car that this player drives, if any: its body and speed.
    struct Driving {
        ThingId machine;
        Body body;
        double speed;
        std::size_t seats;
    };
    void step(const PlayScene& scene, const std::function<std::optional<Driving>(const std::string&)>& driving, PlayOrders& orders);
    void forget(const std::string& player, PlayOrders& orders);

    // Passengers who have just got in: they need a seat (`id`) in that machine, and a body (`id` + 1) on it.
    struct Boarding {
        std::string driver;
        ThingId machine, id;
        std::string skin;
    };
    std::vector<Boarding> boarding;
    ThingId passenger_of(const std::string& driver) const {
        const auto task = tasks_.find(driver);
        return task == tasks_.end() ? 0 : task->second.passenger;
    }

    bool is_working(const std::string& player) const { return tasks_.contains(player); }
    std::function<std::uint32_t()> next_menu;
    // Queues an exchange and calls back with whether it was done.
    std::function<void(Exchange, std::function<void(bool, PlayOrders&)>, PlayOrders&)> exchange;

private:
    struct Piece {
        ThingId id;  // its handle comes right after it
        Spot at;
    };
    struct Task {
        Kind kind;
        Coins pay = 0;
        Spot from, to;
        bool has_passenger = false, handing_over = false, has_parcel = false;
        double since = 0, said = 0;
        std::string label;
        std::vector<Piece> pieces;
        int done = 0;
        ThingId passenger = 0;
    };
    std::optional<Spot> somewhere(const PlayScene& scene, const Spot& from, double least, double most);
    void finish(const std::string& player, Coins pay, std::string_view words, PlayOrders& orders);
    void clear_away(Task& task, PlayOrders& orders);

    Seats& seats_;
    Ledger& ledger_;
    WorkModels models_;
    Rng rng_;
    std::map<std::string, Task> tasks_;
    std::map<std::string, std::uint32_t> menus_;
    // Ears that were cut already, and when they count again.
    std::map<std::tuple<int, int, int>, double> cut_;
    double now_ = 0;
};

}  // namespace play
