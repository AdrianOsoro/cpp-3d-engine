// Lifts. A lift is recognised by its blocks alone, so any built in this way works: on every floor a polished blackstone
// button at the height of the head, and beside it a doorway of iron doors, one or two wide, with a shaft of two by two
// behind. All buttons are straight above each other. See build_lift() in building/lift.hpp.
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "play/orders.hpp"
#include "play/scene.hpp"
#include "play/seats.hpp"

namespace play {

struct LiftShaft {
    int button_x = 0, button_z = 0;
    double cabin_x = 0, cabin_z = 0;      // the middle of the shaft
    int out_x = 0, out_z = 0;             // from the shaft towards the landing
    std::vector<int> floors;              // where feet are, from the lowest up
    struct DoorAt {
        int x, y, z;
    };
    std::vector<DoorAt> doors;            // the lower halves, all floors
    Spot landing(int floor) const;        // where one waits
    std::string floor_name(int floor) const;
};

// Empty if this is not a lift: too few floors, or no doors. `names` for the search are in kLiftBlocks.
extern const std::vector<std::string> kLiftBlocks;
bool is_lift_button(std::string_view state);
Search lift_search(int button_x, int button_y, int button_z);
std::optional<LiftShaft> read_lift(int button_x, int button_z, std::string_view button_state, const std::vector<FoundBlock>& found);

class Lifts {
public:
    Lifts(Seats& seats, std::uint16_t cabin_model) : seats_(seats), cabin_model_(cabin_model) {}

    void clicked(const PlayerEvent& event, PlayOrders& orders);
    void hear(const PlayNews& news, const PlayScene& scene, PlayOrders& orders);
    bool picked(const PlayerEvent& event, const PlayScene& scene, PlayOrders& orders);  // false if it was another menu
    void step(double seconds, const PlayScene& scene, PlayOrders& orders);
    bool wants_out(const std::string& player, PlayOrders& orders);
    void forget(const std::string& player);  // they left

    bool is_busy() const { return !rides_.empty(); }
    std::function<std::uint32_t()> next_menu;

private:
    struct Asked {
        std::string player, state;
        int x, y, z;
    };
    struct Offer {
        LiftShaft shaft;
        int from;
        double until;
    };
    struct Ride {
        LiftShaft shaft;
        std::string player;
        int from, to;
        ThingId cabin;
        double y = 0, speed = 0, clock = 0;
        enum class Part : std::uint8_t { stepping_in, moving, stepping_out } part = Part::stepping_in;
        double shown = 0;
    };
    using ShaftKey = std::pair<int, int>;
    void doors(const LiftShaft& shaft, int floor, bool open, PlayOrders& orders) const;

    Seats& seats_;
    std::uint16_t cabin_model_;
    std::vector<Asked> asked_, sent_;
    std::map<std::string, std::pair<std::uint32_t, Offer>> offers_;
    std::map<ShaftKey, Ride> rides_;
    double now_ = 0;
};

}  // namespace play
