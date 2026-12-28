#include "play/lifts.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <set>

#include "core/world.hpp"
#include "life/traffic.hpp"

namespace play {

namespace {

constexpr std::string_view kButton = "polished_blackstone_button", kDoor = "iron_door";
constexpr int kSearchSide = 3;
constexpr int kAboveFeet = 1;          // the button, from the feet
constexpr double kSeatAboveFeet = 0.6; // so that the eyes are where they are when standing
constexpr double kStepIn = 0.9;        // seconds
constexpr double kSpeedUp = 5, kTopSpeed = 11;
constexpr double kOfferLasts = 30;
constexpr double kNear = 6;            // someone who picks a floor must still be this close

Dir facing_of(std::string_view state) {
    for (const Dir d : all_dirs) {
        if (state.contains(std::string("facing=") + std::string(name_of(d)))) {
            return d;
        }
    }
    return Dir::north;
}

double eased(double t) { return t * t * (3 - 2 * t); }

}  // namespace

const std::vector<std::string> kLiftBlocks{std::string(kButton), std::string(kDoor)};

bool is_lift_button(std::string_view state) { return state.starts_with(kButton) && state.contains("face=wall"); }

Search lift_search(int x, int y, int z) {
    // 7 x 7 columns; the most a search may cover allows far more than the world is high.
    return {x - kSearchSide, std::max(bottom_y, y - 250), z - kSearchSide, x + kSearchSide, std::min(top_y, y + 250), z + kSearchSide, kLiftBlocks};
}

Spot LiftShaft::landing(int floor) const {
    // Two blocks in front of the doors' wall.
    return {cabin_x + out_x * 2.9, static_cast<double>(floors[static_cast<std::size_t>(floor)]), cabin_z + out_z * 2.9};
}

std::string LiftShaft::floor_name(int floor) const {
    return floor == 0 ? "Ground floor" : floor + 1 == static_cast<int>(floors.size()) ? std::format("Floor {} (top)", floor) : std::format("Floor {}", floor);
}

std::optional<LiftShaft> read_lift(int x, int z, std::string_view state, const std::vector<FoundBlock>& found) {
    const Dir out = facing_of(state);
    LiftShaft shaft;
    shaft.button_x = x;
    shaft.button_z = z;
    shaft.out_x = dx(out);
    shaft.out_z = dz(out);
    for (const FoundBlock& b : found) {
        if (b.x == x && b.z == z && is_lift_button(b.state) && facing_of(b.state) == out) {
            shaft.floors.push_back(b.y - kAboveFeet);
        }
    }
    std::ranges::sort(shaft.floors);
    // The wall is behind the button, and the doors stand in it, on one side.
    const int wall_x = x - dx(out), wall_z = z - dz(out);
    std::set<int> doorway;  // along the wall, from the button
    const auto along = [&](const FoundBlock& b) { return dx(out) != 0 ? b.z - wall_z : b.x - wall_x; };
    const auto in_wall = [&](const FoundBlock& b) { return b.state.starts_with(kDoor) && (dx(out) != 0 ? b.x == wall_x : b.z == wall_z); };
    for (const FoundBlock& b : found) {
        if (in_wall(b) && std::abs(along(b)) == 1) {
            doorway.insert(along(b));
        }
    }
    if (doorway.empty() || shaft.floors.size() < 2) {
        return std::nullopt;
    }
    const int side = *doorway.begin();
    for (const FoundBlock& b : found) {
        if (in_wall(b) && b.state.contains("half=lower") && (along(b) == side || along(b) == 2 * side) && std::ranges::contains(shaft.floors, b.y)) {
            shaft.doors.push_back({b.x, b.y, b.z});
        }
    }
    // Every floor needs a door, or it is a decoration.
    std::erase_if(shaft.floors, [&](int y) { return std::ranges::none_of(shaft.doors, [&](const auto& d) { return d.y == y; }); });
    if (shaft.floors.size() < 2) {
        return std::nullopt;
    }
    // The middle of a shaft of two by two behind a doorway of two.
    const double middle = side * 1.5;
    shaft.cabin_x = wall_x + 0.5 + (dx(out) != 0 ? -dx(out) * 1.5 : middle);
    shaft.cabin_z = wall_z + 0.5 + (dz(out) != 0 ? -dz(out) * 1.5 : middle);
    return shaft;
}

void Lifts::doors(const LiftShaft& shaft, int floor, bool open, PlayOrders& orders) const {
    for (const auto& d : shaft.doors) {
        if (d.y == shaft.floors[static_cast<std::size_t>(floor)]) {
            orders.doors.push_back({d.x, d.y, d.z, open});
        }
    }
}

void Lifts::clicked(const PlayerEvent& e, PlayOrders& orders) {
    if (seats_.find(e.player) != nullptr || std::ranges::contains(asked_, e.player, &Asked::player) || std::ranges::contains(sent_, e.player, &Asked::player)) {
        return;
    }
    asked_.push_back({e.player, e.text, e.x, e.y, e.z});
    orders.words.push_back({e.player, Where::sound, "minecraft:block.note_block.chime"});
}

void Lifts::hear(const PlayNews& news, const PlayScene& scene, PlayOrders& orders) {
    now_ = scene.now;
    for (std::size_t i = 0; i < sent_.size() && i < news.found.size(); ++i) {
        const Asked& a = sent_[i];
        const auto shaft = read_lift(a.x, a.z, a.state, news.found[i]);
        if (!shaft) {
            continue;  // just a button
        }
        const auto here = std::ranges::find(shaft->floors, a.y - kAboveFeet);
        if (here == shaft->floors.end()) {
            continue;
        }
        if (rides_.contains({a.x, a.z})) {
            orders.words.push_back({a.player, Where::action_bar, "The lift is on its way. Press again in a moment."});
            continue;
        }
        const int from = static_cast<int>(here - shaft->floors.begin()), count = static_cast<int>(shaft->floors.size());
        Menu menu{a.player, next_menu(), "Which floor?", {}};
        // A menu holds 54; a taller tower shows every second or third floor, and always the ends.
        constexpr int kMost = 54;
        const int every = (count + kMost - 2) / (kMost - 1);
        for (int f = 0; f < count; ++f) {
            if (f % every == 0 || f + 1 == count) {
                menu.choices.push_back({f == from ? "lime_dye" : f == 0 ? "oak_door" : f + 1 == count ? "sea_lantern" : "stone_button", shaft->floor_name(f), f == from ? "You are here" : ""});
            }
        }
        offers_[a.player] = {menu.number, {*shaft, from, now_ + kOfferLasts}};
        orders.menus.push_back(std::move(menu));
    }
    sent_ = std::move(asked_);
    asked_.clear();
    for (const Asked& a : sent_) {
        orders.searches.push_back(lift_search(a.x, a.y, a.z));
    }
}

bool Lifts::picked(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    const auto found = offers_.find(e.player);
    if (found == offers_.end() || found->second.first != e.thing) {
        return false;
    }
    const Offer offer = found->second.second;
    offers_.erase(found);
    const int count = static_cast<int>(offer.shaft.floors.size()), every = (count + 52) / 53;
    const int to = std::min(e.x * every, count - 1);
    const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
    const Spot start = offer.shaft.landing(offer.from);
    if (viewer == scene.viewers.end() || e.x < 0 || to == offer.from || scene.now > offer.until || seats_.find(e.player) != nullptr) {
        return true;
    }
    if (std::hypot(viewer->at.x - start.x, viewer->at.z - start.z) > kNear || std::abs(viewer->at.y - start.y) > 3) {
        orders.words.push_back({e.player, Where::action_bar, "You walked away from the lift."});
        return true;
    }
    const std::pair key{offer.shaft.button_x, offer.shaft.button_z};
    if (rides_.contains(key)) {
        orders.words.push_back({e.player, Where::action_bar, "Somebody was quicker. Press again in a moment."});
        return true;
    }
    Ride ride{offer.shaft, e.player, offer.from, to, scene.take_ids(2)};
    ride.y = start.y;
    const float yaw = yaw_of(offer.shaft.out_x, offer.shaft.out_z);
    Sitter sitter;
    sitter.seat = ride.cabin + 1;
    sitter.carrier = Carrier::lift;
    sitter.on = ride.cabin;
    sitter.at = {viewer->at.x, viewer->at.y + kSeatAboveFeet, viewer->at.z};
    sitter.yaw = yaw;
    sitter.since = scene.now;
    if (!seats_.sit(e.player, sitter, start, orders)) {
        return true;
    }
    orders.models.push_back({ride.cabin, cabin_model_, {offer.shaft.cabin_x, ride.y, offer.shaft.cabin_z}, yaw, 0});
    doors(ride.shaft, ride.from, true, orders);
    orders.words.push_back({e.player, Where::sound, "minecraft:block.iron_door.open"});
    rides_.emplace(key, std::move(ride));
    return true;
}

void Lifts::step(double seconds, const PlayScene& scene, PlayOrders& orders) {
    std::erase_if(offers_, [&](const auto& entry) { return scene.now > entry.second.second.until; });
    for (auto it = rides_.begin(); it != rides_.end();) {
        Ride& r = it->second;
        const Sitter* sitter = seats_.find(r.player);
        if (sitter == nullptr || sitter->on != r.cabin) {
            // They have gone; the server took them back to where they got in.
            doors(r.shaft, r.from, false, orders);
            doors(r.shaft, r.to, false, orders);
            orders.remove.push_back(r.cabin);
            it = rides_.erase(it);
            continue;
        }
        r.clock += seconds;
        const Spot cabin{r.shaft.cabin_x, r.y + kSeatAboveFeet, r.shaft.cabin_z};
        const float yaw = yaw_of(r.shaft.out_x, r.shaft.out_z);
        const double goal = r.shaft.floors[static_cast<std::size_t>(r.to)];
        switch (r.part) {
            case Ride::Part::stepping_in: {
                const double left = std::max(1.0, (kStepIn - r.clock) / seconds + 1);
                const Spot& at = sitter->at;
                seats_.move(r.player, {at.x + (cabin.x - at.x) / left, at.y + (cabin.y - at.y) / left, at.z + (cabin.z - at.z) / left}, yaw, orders);
                if (r.clock >= kStepIn) {
                    seats_.move(r.player, cabin, yaw, orders);
                    doors(r.shaft, r.from, false, orders);
                    r.part = Ride::Part::moving;
                    r.clock = 0;
                }
                break;
            }
            case Ride::Part::moving: {
                const double left = std::abs(goal - r.y), sign = goal > r.y ? 1 : -1;
                r.speed = std::min({r.speed + kSpeedUp * seconds, kTopSpeed, std::sqrt(2 * kSpeedUp * left) + 0.15});
                r.y = r.speed * seconds >= left ? goal : r.y + sign * r.speed * seconds;
                orders.steps.push_back({r.cabin, {cabin.x, r.y, cabin.z}, yaw, 0});
                seats_.move(r.player, {cabin.x, r.y + kSeatAboveFeet, cabin.z}, yaw, orders);
                if (scene.now - r.shown > 0.4) {
                    r.shown = scene.now;
                    const auto near = std::ranges::min_element(r.shaft.floors, {}, [&](int y) { return std::abs(y - r.y); });
                    orders.words.push_back({r.player, Where::action_bar, std::format("{} {}", sign > 0 ? "▲" : "▼", r.shaft.floor_name(static_cast<int>(near - r.shaft.floors.begin())))});
                }
                if (r.y == goal) {
                    r.part = Ride::Part::stepping_out;
                    r.clock = 0;
                    doors(r.shaft, r.to, true, orders);
                    orders.words.push_back({r.player, Where::sound, "minecraft:block.note_block.bell"});
                    orders.words.push_back({r.player, Where::action_bar, r.shaft.floor_name(r.to)});
                }
                break;
            }
            case Ride::Part::stepping_out: {
                const Spot out = r.shaft.landing(r.to);
                const double t = eased(std::min(1.0, r.clock / kStepIn));
                seats_.move(r.player, {cabin.x + (out.x - cabin.x) * t, cabin.y, cabin.z + (out.z - cabin.z) * t}, yaw, orders);
                if (r.clock >= kStepIn) {
                    seats_.stand_up(r.player, out, yaw, orders);
                    doors(r.shaft, r.to, false, orders);
                    orders.remove.push_back(r.cabin);
                    it = rides_.erase(it);
                    continue;
                }
                break;
            }
        }
        ++it;
    }
}

bool Lifts::wants_out(const std::string& player, PlayOrders& orders) {
    const auto ride = std::ranges::find_if(rides_, [&](const auto& entry) { return entry.second.player == player; });
    if (ride == rides_.end()) {
        return false;
    }
    const Ride& r = ride->second;
    if (r.part == Ride::Part::moving) {
        // Between two floors there is nowhere to go; asking for the seat again tells the server to be patient.
        seats_.refuge(player, r.shaft.landing(r.from), orders);
        orders.words.push_back({player, Where::action_bar, "Wait until the lift stops."});
        return true;
    }
    const int floor = r.part == Ride::Part::stepping_in ? r.from : r.to;
    seats_.stand_up(player, r.shaft.landing(floor), yaw_of(r.shaft.out_x, r.shaft.out_z), orders);
    return true;  // the doors are closed in the next step
}

void Lifts::forget(const std::string& player) {
    offers_.erase(player);
    std::erase_if(asked_, [&](const Asked& a) { return a.player == player; });
}

}  // namespace play
