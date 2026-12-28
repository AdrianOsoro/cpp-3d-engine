#include "play/taxi.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <queue>
#include <set>

namespace {

constexpr double kStreet = 45;          // a lane this near will do
constexpr double kFarthestCall = 260;   // blocks of road that a taxi comes from
constexpr double kNearest = 7;          // to get in
constexpr double kDriveAtMost = 1400;   // blocks; further than this only the quick way is offered
constexpr double kWaits = 60;           // seconds
constexpr double kComing = 120;
constexpr double kSentWithin = 30;
constexpr Coins kTransferFee = 4;

bool for_taxis(Way way) { return way == Way::street || way == Way::boulevard || way == Way::paved || way == Way::freeway; }

double away_from(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

}  // namespace

std::optional<LanePlace> nearest_lane(const Network& network, const Spot& to, double within) {
    LanePlace best;
    best.away = within;
    const RegionKey low = region_of(to.x - within, to.z - within), high = region_of(to.x + within, to.z + within);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            if (!network.has({rx, rz})) {
                continue;
            }
            for (const Stretch& s : network.stretches({rx, rz})) {
                const Lane& lane = network.lanes()[static_cast<std::size_t>(s.lane)];
                if (!for_taxis(lane.way) || away_from(s.middle, to) > best.away + (s.to - s.from) / 2 + 2) {
                    continue;
                }
                for (double t = s.from; t <= s.to; t += 2) {
                    // Not within a junction's mouth, where it would block the crossing.
                    constexpr double kClear = 6;
                    const double away = away_from(lane.path.at(t).at, to);
                    if (away < best.away && t > lane.begin + kClear && t < lane.end - kClear) {
                        best = {s.lane, t, away};
                    }
                }
            }
        }
    }
    return best.lane >= 0 ? std::optional(best) : std::nullopt;
}

std::optional<Route> find_route(const Network& network, LanePlace from, LanePlace to, double wheelbase) {
    const auto lane = [&](int id) -> const Lane& { return network.lanes()[static_cast<std::size_t>(id)]; };
    Route route;
    route.errand.last_lane = to.lane;
    route.errand.stop_at = to.along;
    if (from.lane == to.lane && to.along > from.along + 1) {
        route.length = to.along - from.along;
        return route;
    }
    struct Known {
        double cost = 1e18;
        int turn = -1, before = -1;
        bool done = false;
    };
    std::map<int, Known> known;  // by lane; cost up to its begin
    using Entry = std::pair<double, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    const auto leave = [&](int id, double cost) {
        for (const int turn : lane(id).turns) {
            const Lane& t = lane(turn);
            constexpr double kSharpest = 150;
            // The same rules as for the rest of the traffic, or it would swing over the kerb.
            const bool only_way = lane(id).turns.size() == 1;
            if ((!only_way && (t.radius < wheelbase * 1.5 || t.bend > kSharpest)) || !for_taxis(lane(t.to).way)) {
                continue;
            }
            const double total = cost + (t.end - t.begin) + 8;  // every junction costs time
            Known& k = known[t.to];
            if (total < k.cost && !k.done) {
                k.cost = total;
                k.turn = turn;
                k.before = id;
                open.emplace(total, t.to);
            }
        }
    };
    leave(from.lane, lane(from.lane).end - from.along);
    while (!open.empty()) {
        const auto [cost, id] = open.top();
        open.pop();
        Known& k = known[id];
        if (k.done || cost > k.cost) {
            continue;
        }
        k.done = true;
        if (id == to.lane) {
            break;
        }
        leave(id, cost + lane(id).end - lane(id).begin);
    }
    const auto goal = known.find(to.lane);
    if (goal == known.end() || !goal->second.done) {
        return std::nullopt;
    }
    route.length = goal->second.cost + to.along - lane(to.lane).begin;
    // Back from the goal. The first lane may be the goal's as well, after a round trip; it is done when we are back at it.
    for (int id = to.lane;;) {
        const Known& k = known.at(id);
        route.errand.turns[k.before] = k.turn;
        if (k.before == from.lane) {
            break;
        }
        id = k.before;
    }
    if (from.lane == to.lane) {
        route.errand.last_lane = -1;  // it would stop at once; the caller sends it on when it is round
        return std::nullopt;
    }
    return route;
}

Coins fare_for(double blocks) { return 3 + static_cast<Coins>(std::min(blocks, 20000.0) / 60); }

const Vehicle* Taxis::vehicle(ThingId id, const PlayScene& scene) const {
    const auto v = std::ranges::find(scene.traffic.vehicles(), id, &Vehicle::id);
    return v == scene.traffic.vehicles().end() ? nullptr : &*v;
}

bool Taxis::send_to(ThingId id, const Spot& to, const PlayScene& scene, double& length, Spot& stop) const {
    const Vehicle* v = vehicle(id, scene);
    if (v == nullptr) {
        return false;
    }
    const Network& net = scene.network;
    const auto lane = [&](int n) -> const Lane& { return net.lanes()[static_cast<std::size_t>(n)]; };
    // Where it can first choose: the lane it is on, or the one it is turning into.
    LanePlace from{v->lanes.back(), v->front, 0};
    double before = 0;
    if (lane(from.lane).is_turn() || (v->may_cross && v->next_turn >= 0)) {
        const int turn = lane(from.lane).is_turn() ? from.lane : v->next_turn;
        before = lane(turn).end - lane(turn).begin;
        from = {lane(turn).to, lane(lane(turn).to).begin, 0};
    }
    const double wheelbase = fleet_.kinds[static_cast<std::size_t>(v->kind)].wheelbase;
    std::optional<Route> best;
    // The nearest lane may lead the wrong way with nowhere to turn, so the others beside it get a chance too.
    std::set<int> tried;
    for (const double ox : {0.0, 9.0, -9.0}) {
        for (const double oz : {0.0, 9.0, -9.0}) {
            const auto goal = nearest_lane(net, {to.x + ox, to.y, to.z + oz}, kStreet);
            if (!goal || !tried.insert(goal->lane).second) {
                continue;
            }
            auto route = find_route(net, from, *goal, wheelbase);
            if (route && (!best || route->length < best->length)) {
                stop = lane(goal->lane).path.at(goal->along).at;
                best = std::move(route);
            }
        }
    }
    if (!best) {
        return false;
    }
    length = best->length + before;
    return scene.traffic.send(id, std::move(best->errand));
}

void Taxis::call(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    if (seats_.find(player) != nullptr) {
        say(player, "You are sitting in something already.", orders);
        return;
    }
    if (trips_.contains(player)) {
        say(player, "Your taxi is on its way.", orders);
        return;
    }
    const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
    if (viewer == scene.viewers.end()) {
        return;
    }
    const auto here = nearest_lane(scene.network, viewer->at, kStreet);
    if (!here) {
        say(player, "No taxi can get here. Find a paved road first.", orders);
        offer(player, scene, orders);  // the quick way needs no road
        return;
    }
    const Spot at = viewer->at;
    std::vector<std::pair<double, ThingId>> near;
    for (const Vehicle& v : scene.traffic.vehicles()) {
        if (is_taxi(v) && !v.errand) {
            near.emplace_back(away_from(scene.traffic.bodies(v).vehicle.middle, at), v.id);
        }
    }
    std::ranges::sort(near);
    Trip trip;
    trip.since = scene.now;
    for (std::size_t i = 0; i < near.size() && i < 4 && trip.vehicle == 0; ++i) {
        double length = 0;
        if (send_to(near[i].second, at, scene, length, trip.stop)) {
            if (length < kFarthestCall) {
                trip.vehicle = near[i].second;
            } else {
                scene.traffic.send(near[i].second, std::nullopt);
            }
        }
    }
    // None is free nearby, so one comes round the corner.
    const auto kind = std::ranges::find_if(fleet_.kinds, [](const VehicleKind& k) { return k.name.contains("taxi"); });
    if (trip.vehicle == 0 && kind != fleet_.kinds.end()) {
        std::vector<std::pair<double, const Stretch*>> places;
        const RegionKey region = region_of(at.x, at.z);
        for (int rx = region.first - 1; rx <= region.first + 1; ++rx) {
            for (int rz = region.second - 1; rz <= region.second + 1; ++rz) {
                if (!scene.network.has({rx, rz})) {
                    continue;
                }
                for (const Stretch& s : scene.network.stretches({rx, rz})) {
                    const double away = away_from(s.middle, at);
                    if (away > 45 && away < 130 && scene.is_built(s.middle.x, s.middle.z) && for_taxis(scene.network.lanes()[static_cast<std::size_t>(s.lane)].way)) {
                        places.emplace_back(away, &s);
                    }
                }
            }
        }
        std::ranges::sort(places, {}, [](const auto& p) { return std::pair(p.first, p.second->lane); });
        for (std::size_t i = 0; i < places.size() && i < 24 && trip.vehicle == 0; ++i) {
            const Stretch& s = *places[i].second;
            const ThingId id = scene.take_ids(8);  // as many as any vehicle of the traffic has
            const auto index = scene.traffic.place(s.lane, (s.from + s.to) / 2, static_cast<int>(kind - fleet_.kinds.begin()), id);
            if (!index) {
                continue;
            }
            double length = 0;
            if (send_to(id, at, scene, length, trip.stop) && length < 2 * kFarthestCall) {
                trip.vehicle = id;
                new_vehicles.push_back(id);
            } else {
                scene.traffic.remove(*index);
            }
        }
    }
    if (trip.vehicle == 0) {
        say(player, "All taxis are busy. Try again in a moment, or a little further along the road.", orders);
        return;
    }
    say(player, "A taxi is on its way. Click it to get in.", orders);
    trips_[player] = trip;
}

bool Taxis::wave(const Viewer& viewer, const PlayScene& scene, PlayOrders& orders) {
    constexpr double kSeen = 45, kStraight = 0.97;
    if (seats_.find(viewer.name) != nullptr || trips_.contains(viewer.name)) {
        return false;
    }
    const double yaw = viewer.yaw * std::numbers::pi / 180;
    for (const Vehicle& v : scene.traffic.vehicles()) {
        const Spot at = scene.traffic.bodies(v).vehicle.middle;
        const double away = away_from(at, viewer.at);
        if (!is_taxi(v) || v.errand || away > kSeen || away < 1 || (-std::sin(yaw) * (at.x - viewer.at.x) + std::cos(yaw) * (at.z - viewer.at.z)) / away < kStraight) {
            continue;
        }
        Trip trip;
        trip.vehicle = v.id;
        trip.since = scene.now;
        double length = 0;
        if (send_to(v.id, viewer.at, scene, length, trip.stop) && length < kFarthestCall) {
            trips_[viewer.name] = trip;
            orders.words.push_back({viewer.name, Where::action_bar, "The taxi has seen you."});
            return true;
        }
        scene.traffic.send(trip.vehicle, std::nullopt);
    }
    return false;
}

bool Taxis::board(const std::string& player, const Vehicle& v, const PlayScene& scene, PlayOrders& orders) {
    const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(v.kind)];
    const Handling handling = handling_of(kind);
    const Body body = scene.traffic.bodies(v).vehicle;
    // The first seat belongs to the driver.
    std::size_t place = 1;
    while (place < handling.seats.size() && seats_.is_taken(Carrier::traffic, v.id, place)) {
        ++place;
    }
    if (viewer == scene.viewers.end() || place >= handling.seats.size() || away_from(viewer->at, body.middle) > kNearest + body.length / 2) {
        return false;
    }
    Sitter sitter;
    sitter.seat = scene.take_ids(1);
    sitter.carrier = Carrier::traffic;
    sitter.on = v.id;
    sitter.place = place;
    sitter.at = seat_place(handling.seats[place], body);
    sitter.yaw = yaw_of(body.along_x, body.along_z);
    sitter.since = scene.now;
    return seats_.sit(player, sitter, viewer->at, orders);
}

bool Taxis::clicked(const std::string& player, ThingId id, const PlayScene& scene, PlayOrders& orders) {
    const Vehicle* v = vehicle(id, scene);
    if (v == nullptr) {
        return false;
    }
    if (seats_.find(player) != nullptr) {
        return true;
    }
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(v->kind)];
    const bool closed = !kind.crew.empty() || kind.name.contains("police") || kind.name.contains("fire") || kind.name.contains("ambulance");
    const auto mine = trips_.find(player);
    if (closed || kind.name.contains("bus") || kind.name.contains("coach")) {
        orders.words.push_back({player, Where::action_bar, closed ? "There is no room for a passenger." : "The bus takes passengers at its stops."});
        return closed;  // the lines have their own rules
    }
    if (v->errand && (mine == trips_.end() || mine->second.vehicle != id)) {
        orders.words.push_back({player, Where::action_bar, "Sorry, I am taken."});
        return true;
    }
    if (mine != trips_.end() && mine->second.vehicle != id) {
        scene.traffic.send(mine->second.vehicle, std::nullopt);  // the one that was called is not needed any more
        trips_.erase(mine);
    }
    if (!board(player, *v, scene, orders)) {
        orders.words.push_back({player, Where::action_bar, "Come a little closer."});
        return true;
    }
    Trip trip;
    trip.vehicle = id;
    trip.since = scene.now;
    trip.part = is_taxi(*v) ? Trip::Part::aboard : Trip::Part::lift;
    trips_[player] = trip;
    if (is_taxi(*v)) {
        Errand wait;
        wait.hold = true;
        scene.traffic.send(id, wait);
        offer(player, scene, orders);
    } else {
        static constexpr std::array<std::string_view, 5> kWelcome{"Hop in! I am just driving about. Crouch when you want to get out.", "Sure, there is room. Crouch when you want to get out.",
                                                                 "Going my way? Mind the shopping bags. Crouch to get out.", "Company! Lovely. Say when: just crouch.", "I can take you a bit of the way. Crouch to get out."};
        say(player, std::string(kWelcome[id / 8 % kWelcome.size()]), orders);
    }
    return true;
}

void Taxis::offer(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
    if (viewer == scene.viewers.end()) {
        return;
    }
    // The nearest of every sort, then a few more by distance.
    constexpr std::size_t kMost = 27;
    std::vector<KnownPlace> chosen;
    std::map<std::string, int> sorts;
    for (KnownPlace& place : places_near(scene.network, viewer->at.x, viewer->at.z, 4)) {
        const double away = away_from(place.at, viewer->at);
        const int most = place.kind == PlaceKind::city ? 4 : place.kind == PlaceKind::village ? 3 : 1;
        if (away > 40 && chosen.size() < kMost && sorts[place.sort]++ < most) {
            chosen.push_back(std::move(place));
        }
    }
    if (chosen.empty()) {
        say(player, "There is nowhere to go from here.", orders);
        return;
    }
    Menu menu{player, next_menu(), std::format("Where to? You have {} coins", ledger_.account(player).balance), {}};
    static const std::map<std::string, std::string> kIcons{{"city", "light_blue_stained_glass"}, {"capital", "golden_helmet"}, {"castle", "stone_bricks"}, {"village", "oak_door"}, {"beach", "sand"}, {"airport", "elytra"}, {"harbour", "oak_boat"}, {"cathedral", "bell"},
                                                              {"theme park", "firework_rocket"}, {"zoo", "bone"}, {"race track", "saddle"}, {"ski resort", "snow_block"}, {"camp site", "campfire"}};
    for (const KnownPlace& place : chosen) {
        const double away = away_from(place.at, viewer->at);
        const auto icon = kIcons.find(place.sort);
        menu.choices.push_back({icon == kIcons.end() ? "map" : icon->second, place.name, std::format("{}, {}\n{} coins", place.sort, way_to(viewer->at, place.at), fare_for(away) + (away > kDriveAtMost ? kTransferFee : 0))});
    }
    offers_[player] = {menu.number, std::move(chosen)};
    orders.menus.push_back(std::move(menu));
}

bool Taxis::picked(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    const auto found = offers_.find(e.player);
    if (found == offers_.end() || found->second.menu != e.thing) {
        return false;
    }
    const Offer offer = std::move(found->second);
    offers_.erase(found);
    const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
    const auto trip = trips_.find(e.player);
    const bool aboard = trip != trips_.end() && trip->second.part == Trip::Part::aboard;
    if (e.what == Happening::closed || e.x < 0 || e.x >= static_cast<int>(offer.places.size()) || viewer == scene.viewers.end()) {
        if (aboard) {
            say(e.player, "Take your time. Click the taxi again when you know, or crouch to get out.", orders);
            end(e.player, scene, orders);
        }
        return true;
    }
    const KnownPlace& place = offer.places[static_cast<std::size_t>(e.x)];
    const double away = away_from(place.at, viewer->at);
    double length = 0;
    Spot stop;
    const bool by_road = aboard && away < kDriveAtMost && send_to(trip->second.vehicle, place.at, scene, length, stop);
    const Coins price = fare_for(away) + (away > kDriveAtMost ? kTransferFee : 0);
    if (!ledger_.spend(e.player, price)) {
        say(e.player, std::format("That is {} coins, and you have {}. There is work in town: /work", price, ledger_.account(e.player).balance), orders);
        end(e.player, scene, orders);
        return true;
    }
    if (by_road) {
        trip->second.part = Trip::Part::driving;
        trip->second.paid = price;
        trip->second.length = length;
        trip->second.to = place;
        trip->second.stop = stop;
        trip->second.since = scene.now;
        say(e.player, std::format("To {}. {} coins, thank you. Sit back and enjoy the view.", place.name, price), orders);
        return true;
    }
    end(e.player, scene, orders);
    transfers_[e.player] = {price, place.name, scene.now};
    orders.words.push_back({e.player, Where::title, place.name + "\nOn the way..."});
    orders.journeys.push_back({e.player, place.at, 0});
    journeys_.push_back(e.player);
    return true;
}

void Taxis::hear(const PlayNews& news, PlayOrders& orders) {
    // Those that could not even begin.
    for (std::size_t i = 0; i < journeys_.size() && i < news.journeys.size(); ++i) {
        const auto found = transfers_.find(journeys_[i]);
        if (!news.journeys[i] && found != transfers_.end()) {
            ledger_.refund(found->first, found->second.paid);
            say(found->first, "That did not work out. You have your money back.", orders);
            transfers_.erase(found);
        }
    }
    journeys_.clear();
}

void Taxis::sent(const PlayerEvent& e, PlayOrders& orders) {
    const auto found = transfers_.find(e.player);
    if (found == transfers_.end()) {
        return;
    }
    if (e.arrived) {
        say(e.player, std::format("Here we are: {}.", found->second.name), orders);
    } else {
        ledger_.refund(e.player, found->second.paid);
        say(e.player, std::format("Nobody has built {} yet, so the driver turned round. You have your money back.", found->second.name), orders);
    }
    transfers_.erase(found);
}

// Ends a trip and puts the passenger down beside the vehicle.
void Taxis::end(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    const auto trip = trips_.find(player);
    if (trip == trips_.end()) {
        return;
    }
    const Sitter* sitter = seats_.find(player);
    if (sitter != nullptr && sitter->carrier == Carrier::traffic) {
        Body body;
        body.middle = {sitter->at.x, sitter->at.y - 0.5, sitter->at.z};
        if (const Vehicle* v = vehicle(sitter->on, scene)) {
            body = scene.traffic.bodies(*v).vehicle;
        }
        // To the pavement: traffic keeps right, so that is the side away from the other lanes.
        const WayOut out = way_out(body, -1);
        seats_.stand_up(player, out.at, out.yaw, orders);
    }
    scene.traffic.send(trip->second.vehicle, std::nullopt);
    trips_.erase(trip);
}

bool Taxis::wants_out(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    const auto trip = trips_.find(player);
    if (trip == trips_.end() || seats_.find(player) == nullptr) {
        return false;
    }
    if (const Vehicle* v = vehicle(trip->second.vehicle, scene); v != nullptr && v->speed > 1.5) {
        // Not at full speed. It stops first; whoever asks again after that can go.
        Errand stop = v->errand.value_or(Errand{});
        stop.hold = true;
        scene.traffic.send(v->id, stop);
        trip->second.said = scene.now;
        stopping_.insert(player);
        orders.words.push_back({player, Where::action_bar, "Hold on, I am stopping."});
        const Spot at = seats_.find(player)->at;
        seats_.refuge(player, at, orders);
        return true;
    }
    if (trip->second.part == Trip::Part::driving) {
        // What was not driven is paid back, rounded down, and never more than was paid.
        const double left = away_from(seats_.find(player)->at, trip->second.to.at), all = std::max(1.0, trip->second.length);
        const Coins back = std::clamp<Coins>(static_cast<Coins>(static_cast<double>(trip->second.paid) * std::min(1.0, left / all) * 0.8), 0, trip->second.paid);
        ledger_.refund(player, back);
        say(player, std::format("Here then? As you like. {} coins back.", back), orders);
    }
    end(player, scene, orders);
    stopping_.erase(player);
    return true;
}

void Taxis::forget(const std::string& player, const PlayScene& scene) {
    if (const auto trip = trips_.find(player); trip != trips_.end()) {
        scene.traffic.send(trip->second.vehicle, std::nullopt);
        trips_.erase(trip);
    }
    if (const auto transfer = transfers_.find(player); transfer != transfers_.end()) {
        ledger_.refund(player, transfer->second.paid);
        transfers_.erase(transfer);
    }
    offers_.erase(player);
    stopping_.erase(player);
}

void Taxis::settle_up() {
    for (const auto& [player, transfer] : transfers_) {
        ledger_.refund(player, transfer.paid);
    }
    for (const auto& [player, trip] : trips_) {
        if (trip.part == Trip::Part::driving) {
            ledger_.refund(player, trip.paid);
        }
    }
    transfers_.clear();
    trips_.clear();
}

bool Taxis::is_needed(ThingId id) const {
    return std::ranges::any_of(trips_, [&](const auto& entry) { return entry.second.vehicle == id; });
}

void Taxis::step(const PlayScene& scene, PlayOrders& orders) {
    for (auto it = transfers_.begin(); it != transfers_.end();) {
        // The place never loaded.
        if (scene.now - it->second.since > kSentWithin) {
            ledger_.refund(it->first, it->second.paid);
            say(it->first, "The road is closed today. You have your money back.", orders);
            it = transfers_.erase(it);
        } else {
            ++it;
        }
    }
    std::vector<std::string> over;
    for (auto& [player, trip] : trips_) {
        const Vehicle* v = vehicle(trip.vehicle, scene);
        const Sitter* sitter = seats_.find(player);
        if (v == nullptr) {
            if (trip.part == Trip::Part::driving) {
                ledger_.refund(player, trip.paid);
                say(player, "The road ends here. You have your money back.", orders);
            } else if (trip.part == Trip::Part::coming) {
                say(player, "Your taxi was held up. Call another one.", orders);
            }
            over.push_back(player);
            continue;
        }
        const Body body = scene.traffic.bodies(*v).vehicle;
        if (sitter != nullptr) {
            const Handling handling = handling_of(fleet_.kinds[static_cast<std::size_t>(v->kind)]);
            seats_.move(player, seat_place(handling.seats[std::min(sitter->place, handling.seats.size() - 1)], body), yaw_of(body.along_x, body.along_z), orders);
        } else if (trip.part != Trip::Part::coming && trip.part != Trip::Part::waiting) {
            over.push_back(player);
            continue;
        }
        const bool stands = v->speed < 0.2;
        if (stopping_.contains(player) && stands) {
            wants_out_soon_.insert(player);
            continue;
        }
        switch (trip.part) {
            case Trip::Part::coming:
                if (stands && away_from(body.middle, trip.stop) < 6) {
                    trip.part = Trip::Part::waiting;
                    trip.since = scene.now;
                    orders.words.push_back({player, Where::action_bar, "Your taxi is here. Click it to get in."});
                    orders.words.push_back({player, Where::sound, "minecraft:block.note_block.bit"});
                } else if (scene.now - trip.since > kComing) {
                    say(player, "Your taxi is stuck in traffic. Call another one.", orders);
                    over.push_back(player);
                }
                break;
            case Trip::Part::waiting:
                if (scene.now - trip.since > kWaits) {
                    say(player, "Your taxi has left without you.", orders);
                    over.push_back(player);
                }
                break;
            case Trip::Part::aboard:
                if (scene.now - trip.since > kWaits) {
                    say(player, "Make up your mind, I have a living to earn!", orders);
                    over.push_back(player);
                }
                break;
            case Trip::Part::driving:
                if (stands && away_from(body.middle, trip.stop) < 6) {
                    say(player, std::format("Here we are: {}. Have a good day!", trip.to.name), orders);
                    over.push_back(player);
                } else if (scene.now - trip.said > 1) {
                    trip.said = scene.now;
                    const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
                    if (viewer != scene.viewers.end()) {
                        orders.words.push_back({player, Where::action_bar, std::format("{} {} - {} blocks", arrow(body.middle, viewer->yaw, trip.stop), trip.to.name, static_cast<int>(away_from(body.middle, trip.stop)))});
                    }
                }
                break;
            case Trip::Part::lift: break;
        }
    }
    for (const std::string& player : wants_out_soon_) {
        wants_out(player, scene, orders);
    }
    wants_out_soon_.clear();
    for (const std::string& player : over) {
        end(player, scene, orders);
        stopping_.erase(player);
    }
}
