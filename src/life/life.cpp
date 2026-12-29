#include "life/life.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <tuple>
#include <numbers>

#include "life/places.hpp"
#include "life/real_walks.hpp"

namespace {

// Distances from a player, in blocks. Things appear beyond the first, up to the second, and go beyond the third.
struct Ring {
    double from, to, gone;
};
constexpr Ring kVehicleRing{34, 112, 146}, kWalkerRing{24, 64, 86}, kRoamerRing{16, 52, 78}, kShipRing{50, 125, 150}, kStillRing{0, 85, 110};
constexpr double kOnTheMove = 3;        // blocks a second; faster than anyone walks about
constexpr double kSecondsAhead = 5, kFarthestAhead = 85, kForgetsBehind = 0.5;
constexpr double kLoaded = 145;         // no farther from a player than this the server surely has the ground
constexpr double kSecondsToPlan = 20;   // so far ahead of a traveller regions are got ready
constexpr double kExplore = 200;        // regions this near are known
constexpr double kInView = 58;          // nearer than this, nothing appears in front of a player's eyes
constexpr double kSettlingIn = 8;       // seconds in which a new player's surroundings may fill up anywhere
constexpr double kNotOnTop = 9;
constexpr int kTriesForATraveller = 10;  // in one step: the street ahead must fill before they are there
constexpr ThingId kIdsForVehicle = 8;
constexpr double kFollowGap = 1.7;
constexpr double kPatience = 90;

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// Vehicles wanted for each block of lane.
double traffic_density(Way way) {
    switch (way) {
        case Way::freeway: return 1 / 42.0;
        case Way::boulevard: return 1 / 38.0;
        case Way::street: return 1 / 70.0;
        case Way::paved: return 1 / 75.0;
        case Way::dirt: return 1 / 130.0;
        case Way::old_town: return 1 / 60.0;
        case Way::sea: return 0;
        case Way::tram: return 0;  // see Lane::trams_apart
    }
    return 0;
}

// Squares and the ground between houses.
constexpr int kCommonsAtOnce = 384;      // cells asked for in one step
constexpr double kCommonsKept = 100, kLookAgain = 90;
constexpr double kSquare = 24, kMiddleOfTown = 42, kElsewhere = 110;  // cells for one person
constexpr int kMarketSquare = 66;        // blocks to a side

constexpr double kElbowRoom = 1.1;       // between two who walk the same way

}  // namespace

Life::Life(std::uint64_t seed, Limits limits, std::shared_ptr<const RealRoads> real)
    : full_(limits), limits_(limits), rng_(stream_seed(seed, "life")), fleet_(make_fleet()), network_(seed, std::move(real)), walkways_(network_), traffic_(network_, fleet_, seed), shipping_(network_, fleet_, seed) {
    parts_ = make_parts(stream_seed(seed, "parts"));
    woods_ = stream_seed(network_.atlas().seed(), "country green");  // the noise that country.cpp plants trees by
}

void Life::set_busyness(double share) {
    limits_ = full_;
    for (int* limit : {&limits_.vehicles, &limits_.all_vehicles, &limits_.trams, &limits_.all_trams, &limits_.parked, &limits_.all_parked, &limits_.people, &limits_.all_people, &limits_.roaming_people,
                       &limits_.all_roaming_people, &limits_.animals, &limits_.all_animals, &limits_.ships, &limits_.all_ships}) {
        *limit = static_cast<int>(*limit * share);
    }
}

ThingId Life::take_ids(ThingId count) {
    const ThingId first = next_id_;
    next_id_ += count;
    return first;
}

double Life::nearest_viewer(double x, double z) const {
    double best = 1e9;
    for (const Watcher& w : watchers_) {
        best = std::min(best, away_from(w, x, z));
    }
    return best;
}

// How far off this is for somebody on the move: what lies ahead counts from where they will be in some seconds, and what
// lies behind is soon out of mind. For those who stand still or walk it is simply the distance.
double Life::away_from(const Watcher& w, double x, double z) {
    const double dx = x - w.viewer.at.x, dz = z - w.viewer.at.z, plain = std::hypot(dx, dz), speed = w.speed();
    if (speed < kOnTheMove || plain > kLoaded) {
        return plain;
    }
    const double ux = w.vx / speed, uz = w.vz / speed, along = dx * ux + dz * uz;
    if (along < 0) {
        return plain * (1 + std::min(kForgetsBehind, speed / 40));
    }
    const double ahead = std::min({speed * kSecondsAhead, kFarthestAhead, along});
    return std::hypot(dx - ux * ahead, dz - uz * ahead);
}

// Would nobody see it pop up here?
bool Life::may_appear(const Spot& at) const {
    return std::ranges::all_of(watchers_, [&](const Watcher& w) {
        const double away = distance(w.viewer.at, at);
        if (away < kNotOnTop) {
            return false;
        }
        if (away > kInView || time_ - w.since < kSettlingIn) {
            return true;
        }
        const double yaw = w.viewer.yaw * std::numbers::pi / 180;
        const double facing = (-std::sin(yaw) * (at.x - w.viewer.at.x) + std::cos(yaw) * (at.z - w.viewer.at.z)) / away;
        return facing < 0.3;
    });
}

// For somebody on the move: a place that they come to, but do not see yet. What appears elsewhere is soon left behind.
bool Life::appears_ahead(const Watcher& w, const Spot& at) const {
    const double dx = at.x - w.viewer.at.x, dz = at.z - w.viewer.at.z, away = std::hypot(dx, dz);
    return away < kLoaded && dx * w.vx + dz * w.vz > 0 && may_appear(at);
}

bool Life::is_built(double x, double z) const { return built_.contains(region_of(x, z)); }

Setting Life::setting_at(double x, double z) const {
    if (network_.is_real()) {
        return Setting::city;
    }
    const RegionKey region = region_of(x, z);
    if (Network::is_old_town(region)) {
        return Setting::old_town;
    }
    return network_.atlas().city(region.first, region.second) ? Setting::city : Setting::country;
}

double Life::expected_ground(double x, double z) const {
    const RegionKey region = region_of(x, z);
    if (Network::is_old_town(region) && network_.has_capital()) {
        return network_.capital().ground(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(z))) + 1;
    }
    return std::max(network_.atlas().ground(x, z), static_cast<double>(sea_level)) + 1;
}

// On the asphalt of a city street, or on a country road.
bool Life::on_roadway(double x, double z) const {
    const RegionKey region = region_of(x, z);
    if (setting_at(x, z) == Setting::city) {
        using namespace streets;
        for (const double v : {x - region.first * region_size, z - region.second * region_size}) {
            const int nearest = static_cast<int>(std::lround((v - centre) / spacing)) * spacing;
            if (nearest >= first && nearest <= last && std::abs(v - centre - nearest) < edge(is_boulevard(nearest)) + 0.5) {
                return true;
            }
        }
        return false;
    }
    for (const int id : network_.junctions_in(region)) {
        for (const int turn : network_.junctions()[static_cast<std::size_t>(id)].turns) {
            const auto& points = network_.lanes()[static_cast<std::size_t>(turn)].path.points;
            if (std::ranges::any_of(points, [&](const Spot& p) { return std::hypot(p.x - x, p.z - z) < 2.5; })) {
                return true;
            }
        }
    }
    const auto& pieces = network_.stretches(region);
    return std::ranges::any_of(pieces, [&](const Stretch& s) {
        if (std::hypot(s.middle.x - x, s.middle.z - z) > 10) {
            return false;
        }
        const Path& path = network_.lanes()[static_cast<std::size_t>(s.lane)].path;
        for (double t = s.from; t <= s.to; t += 1) {
            const Spot p = path.at(t).at;
            if (std::hypot(p.x - x, p.z - z) < 2.5) {
                return true;
            }
        }
        return false;
    });
}

void Life::ask(const GroundQuestion& question, const Purpose& purpose) {
    orders_.questions.push_back(question);
    purposes_.push_back(purpose);
}

Orders Life::step(const Answers& answers) {
    orders_ = {};
    purposes_.clear();
    hear(answers);
    time_ += kStepSeconds;
    ++steps_;
    explore();
    run_traffic();
    const bool invented = !network_.is_real();
    if (invented) {
        run_signals();
        run_parking();
    }
    run_walkers();
    run_commons();
    run_idlers();
    if (invented) {
        run_posts();
        run_roamers();
        run_ships();
    }
    run_parts();
    sent_ = orders_;
    sent_purposes_ = purposes_;
    lost_.clear();
    return orders_;
}

void Life::hear(const Answers& answers) {
    // Bands only wait for the answers of one step.
    if (std::ranges::none_of(sent_purposes_, [](const Purpose& p) { return p.kind == Purpose::Kind::join_band; })) {
        bands_.clear();
    }
    std::vector<Watcher> now;
    for (const Viewer& viewer : answers.viewers) {
        const auto known = std::ranges::find_if(watchers_, [&](const Watcher& w) { return w.viewer.name == viewer.name && distance(w.viewer.at, viewer.at) < 60; });
        Watcher w{viewer, known == watchers_.end() ? time_ : known->since};
        if (known != watchers_.end()) {
            // Evened out over a second or so: positions come in jumps.
            constexpr double kNew = 0.12;
            w.vx = std::lerp(known->vx, (viewer.at.x - known->viewer.at.x) / kStepSeconds, kNew);
            w.vz = std::lerp(known->vz, (viewer.at.z - known->viewer.at.z) / kStepSeconds, kNew);
        }
        now.push_back(w);
    }
    watchers_ = std::move(now);
    viewers_ = answers.viewers;
    hour_ = answers.hour;
    raining_ = answers.raining;

    const auto note = [&](const auto& sent, const std::vector<bool>& done) {
        for (std::size_t i = 0; i < sent.size() && i < done.size(); ++i) {
            if (!done[i]) {
                lost_.insert(sent[i].id);
            }
        }
    };
    note(sent_.models, answers.models);
    note(sent_.mobs, answers.mobs);
    note(sent_.steps, answers.steps);
    for (std::size_t i = 0; i < sent_.walks.size() && i < answers.walks.size(); ++i) {
        if (!answers.walks[i]) {
            if (const auto r = std::ranges::find(roamers_, sent_.walks[i].id, &Roamer::id); r != roamers_.end()) {
                r->walking = 0;
                r->rest = rng_.range(1, 4);
            } else {
                for (std::size_t p = 0; p < parts_.size(); ++p) {
                    Scene scene(*this, p);
                    parts_[p]->no_way(scene, sent_.walks[i].id);
                }
            }
        }
    }
    for (std::size_t i = 0; i < sent_.where.size() && i < answers.places.size(); ++i) {
        const auto r = std::ranges::find(roamers_, sent_.where[i], &Roamer::id);
        if (r == roamers_.end()) {
            for (std::size_t p = 0; p < parts_.size(); ++p) {
                Scene scene(*this, p);
                parts_[p]->found(scene, sent_.where[i], answers.places[i]);
            }
            continue;
        }
        const Whereabouts& place = answers.places[i];
        if (place.presence == Presence::gone) {
            lost_.insert(r->id);
            continue;
        }
        r->at = place.at;
        if (place.presence == Presence::there && r->walking > 0.5) {
            r->walking = 0;
            r->rest = rng_.range(r->least_rest, r->longest_rest);
        }
    }
    for (std::size_t i = 0; i < sent_purposes_.size() && i < answers.grounds.size(); ++i) {
        hear_ground(sent_purposes_[i], sent_.questions[i], answers.grounds[i]);
    }
}

void Life::hear_ground(const Purpose& purpose, const GroundQuestion& question, const Ground& ground) {
    using Kind = Purpose::Kind;
    const Spot spot{question.x + 0.5, ground.height, question.z + 0.5};
    switch (purpose.kind) {
        case Kind::is_built:
            if (ground.kind == GroundKind::ground && std::abs(ground.height - purpose.expected) < 1.7) {
                built_.insert(purpose.region);
            }
            break;
        case Kind::new_band: {
            if (!is_built(spot.x, spot.z) || std::abs(spot.y - question.y) > 9 || ground.kind == GroundKind::none || ground.kind == GroundKind::not_loaded) {
                break;
            }
            const double woods = smoothstep(0.4, 0.62, fbm2(woods_, spot.x / 85, spot.z / 85, 3));
            const Surroundings here{setting_at(spot.x, spot.z), network_.atlas().climate(spot.x, spot.z), woods, ground};
            auto band = pick_band(here, rng_);
            if (!band || (band->moves != Moves::swims && ground.kind != GroundKind::water && !suits(band->moves, band->people, ground))) {
                break;
            }
            int people = 0, animals = 0;
            for (const Roamer& r : roamers_) {
                ++(r.people ? people : animals);
            }
            const int size = static_cast<int>(band->members.size());
            if (band->people ? people + size > limits_.all_roaming_people : animals + size > limits_.all_animals) {
                break;
            }
            bands_.push_back({*band, spot});
            for (int i = 0; i < size; ++i) {
                const int spread = i == 0 ? 0 : 4;
                ask({question.x + rng_.pick(-spread, spread), static_cast<int>(std::lround(ground.height)), question.z + rng_.pick(-spread, spread), 4},
                    {Kind::join_band, {}, 0, 0, bands_.size() - 1, i});
            }
            break;
        }
        case Kind::join_band: {
            const WaitingBand& waiting = bands_[purpose.index];
            const Band& band = waiting.band;
            const bool frog = band.moves == Moves::walks && ground.kind == GroundKind::water && band.members.front().type == "frog";
            if ((!frog && !suits(band.moves, band.people, ground)) || (band.moves == Moves::walks && on_roadway(spot.x, spot.z))) {
                break;
            }
            Roamer r;
            r.id = take_ids(1);
            r.moves = band.moves;
            r.people = band.people;
            r.home = waiting.home;
            r.at = spot;
            if (band.moves == Moves::swims) {
                r.at.y = ground.height - 1.2;
            } else if (band.moves == Moves::flies) {
                r.at.y = ground.height + 1.5;
            }
            r.reach = band.reach;
            r.pace = band.pace * rng_.range(0.9, 1.1);
            r.least_rest = band.least_rest;
            r.longest_rest = band.longest_rest;
            r.rest = rng_.range(0, band.longest_rest);
            const Being& who = band.members[static_cast<std::size_t>(purpose.member)];
            orders_.mobs.push_back({r.id, who.type, Mind::limited, who.options, r.at, static_cast<float>(rng_.range(-180, 180))});
            roamers_.push_back(std::move(r));
            break;
        }
        case Kind::next_goal: {
            const auto r = std::ranges::find(roamers_, purpose.roamer, &Roamer::id);
            if (r == roamers_.end()) {
                break;
            }
            r->asked = false;
            const bool frog_pond = r->moves == Moves::walks && !r->people && ground.kind == GroundKind::water && ground.depth < 3;
            if ((!suits(r->moves, r->people, ground) && !frog_pond) || (r->moves == Moves::walks && std::abs(ground.height - r->at.y) > 6) ||
                (r->moves == Moves::walks && on_roadway(spot.x, spot.z))) {
                r->rest = 0.5;
                break;
            }
            Spot goal = spot;
            if (r->moves == Moves::swims) {
                goal.y = ground.height - 1 - rng_.unit() * std::min(6, ground.depth - 2) - 0.2;
            } else if (r->moves == Moves::flies) {
                goal.y = ground.height + rng_.range(0.2, 5);
            }
            orders_.walks.push_back({r->id, goal, static_cast<float>(r->pace)});
            r->walking = 0.01;
            break;
        }
        case Kind::car_park: {
            CarPark& park = car_parks_[purpose.index];
            const bool line = purpose.member != 1;
            ++park.answers;
            if (ground.kind == GroundKind::not_loaded) {
                park.state = CarPark::State::unknown;
                park.answers = park.right = 0;
                break;
            }
            park.right += line ? ground.block == "white_concrete" : ground.block == "gray_concrete" || ground.block == "cyan_terracotta";
            if (park.answers == 3) {
                park.state = park.right == 3 ? CarPark::State::yes : CarPark::State::no;
            }
            break;
        }
        case Kind::part: {
            Scene scene(*this, purpose.index);
            parts_[purpose.index]->heard(scene, purpose.member, question, ground);
            break;
        }
        case Kind::common: {
            const auto found = commons_.find(static_cast<int>(purpose.index));
            if (found == commons_.end() || purpose.member >= found->second.asked) {
                break;
            }
            Common& common = found->second;
            common.unloaded = common.unloaded || ground.kind == GroundKind::not_loaded;
            if (const auto square = squares_.find(static_cast<int>(purpose.index)); square != squares_.end() && !square->second->inside[static_cast<std::size_t>(purpose.member)]) {
                common.next.hear(purpose.member, {}, false);  // beside the square: a road, or a garden bed
            } else {
                common.next.hear(purpose.member, ground, setting_at(spot.x, spot.z) == Setting::old_town && on_roadway(spot.x, spot.z));
            }
            if (++common.heard == common.next.size()) {
                common.next.finish();
                common.map = common.next;
                common.usable = true;
                common.again = time_ + (common.unloaded ? 5 : kLookAgain);
                common.asked = common.heard = 0;
                common.unloaded = false;
            }
            break;
        }
        case Kind::post: {
            Post& post = posts_[purpose.index];
            post.asked = false;
            post.again = time_ + 20;
            if (ground.kind == GroundKind::ground && std::abs(ground.height - purpose.expected) < 0.7 && ground.block.contains(post.standing_on)) {
                post.id = take_ids(1);
                post.at.y = ground.height;
                orders_.mobs.push_back({post.id, post.who.type, Mind::none, post.who.options, post.at, post.yaw});
            }
            break;
        }
    }
}

// Gets to know the regions round the players, one in each step, and asks whether they have been built.
void Life::explore() {
    bool added = false;
    std::vector<RegionKey> near;  // the most urgent first
    const auto want = [&](double x, double z) {
        if (const RegionKey region = region_of(x, z); !std::ranges::contains(near, region)) {
            near.push_back(region);
        }
    };
    for (const Watcher& w : watchers_) {
        want(w.viewer.at.x, w.viewer.at.z);
    }
    for (double seconds = 0; seconds <= kSecondsToPlan; seconds += 2) {
        for (const Watcher& w : watchers_) {
            const bool travels = w.speed() > kOnTheMove;
            if (seconds > 0 && !travels) {
                continue;
            }
            const double x = w.viewer.at.x + w.vx * seconds, z = w.viewer.at.z + w.vz * seconds, reach = travels ? kLoaded : kExplore;
            for (const double ox : {0.0, -reach, reach}) {
                for (const double oz : {0.0, -reach, reach}) {
                    want(x + ox, z + oz);
                }
            }
        }
    }
    // A tram cannot turn round. If it set off before the next region is known, its track might end at something that stands there.
    tracks_known_ = !network_.is_real() || std::ranges::all_of(near, [&](const RegionKey& r) { return network_.has(r); });
    for (const RegionKey& region : near) {
        if (!network_.has(region)) {
            if (added) {
                continue;
            }
            if (!network_.prepare(region)) {
                continue;
            }
            network_.add_region(region);
            added = true;
            walkways_.add_region(region);
            if (network_.is_real()) {
                continue;
            }
            if (Network::is_old_town(region)) {
                const CityPlan& plan = network_.capital();
                const Being guard{"mannequin", "variant=wide/steve;head=iron_helmet;chest=iron_chestplate;legs=iron_leggings;feet=iron_boots;hand=iron_spear;offhand=shield"};
                const auto beside_road = [&](const RoadSample& s, double aside, bool face_along, const Being& who) {
                    for (const int side : {-1, 1}) {
                        const double x = s.x - s.along_z * aside * side, z = s.z + s.along_x * aside * side;
                        const double way = face_along ? 1 : -1;
                        posts_.push_back({{std::floor(x) + 0.5, step_height(s.height), std::floor(z) + 0.5}, yaw_of(s.along_x * way, s.along_z * way), who, ""});
                    }
                };
                for (const int g : plan.gates) {
                    const Road& road = plan.roads[static_cast<std::size_t>(g)];
                    std::size_t gate = 0;
                    double best = 1e9;
                    for (std::size_t i = 0; i < road.samples.size(); ++i) {
                        const RoadSample& s = road.samples[i];
                        const int x = static_cast<int>(s.x), z = static_cast<int>(s.z);
                        if (Map<int>::inside(x, z) && plan.wall_distance(x, z) < best) {
                            best = plan.wall_distance(x, z);
                            gate = i;
                        }
                    }
                    constexpr std::size_t kOutside = 22;  // samples are half a block apart
                    if (gate + kOutside < road.samples.size()) {
                        beside_road(road.samples[gate + kOutside], road.width / 2.0 - 0.8, true, guard);
                    }
                    if (gate > kOutside) {
                        beside_road(road.samples[gate - kOutside], road.width / 2.0 - 0.8, false, guard);
                    }
                }
                constexpr std::size_t kCastleRoad = 4;
                const Road& climb = plan.roads[kCastleRoad];
                beside_road(climb.samples[climb.samples.size() - 6], climb.width / 2.0 - 0.8, false, guard);
                for (int x = old_town::quay_x0; x < old_town::quay_x1; x += 13) {
                    if (hash_at(woods_, x, 1, 0) % 3 != 0) {
                        posts_.push_back({{x + 0.5, quay_y + 1.0, old_town::quay_z1 + 0.5}, 0, {"villager", "profession=fisherman;hand=fishing_rod"}, ""});
                    }
                }
            }
        }
        if (built_.contains(region) || time_ < look_again_[region]) {
            continue;
        }
        look_again_[region] = time_ + 2;
        // Some places where a road should be, as near to a player as possible.
        std::vector<std::pair<double, Spot>> places;
        for (const auto* list : {&network_.stretches(region), &walkways_.stretches(region)}) {
            for (const Stretch& s : *list) {
                places.emplace_back(nearest_viewer(s.middle.x, s.middle.z), s.middle);
            }
        }
        if (places.empty() && network_.is_real()) {
            continue;
        }
        if (places.empty()) {
            const double x = region.first * region_size + 256, z = region.second * region_size + 256;
            places.emplace_back(0, Spot{x, expected_ground(x, z), z});
        }
        // Not all in one spot: something may stand there.
        std::ranges::sort(places, {}, &std::pair<double, Spot>::first);
        constexpr std::size_t kProbes = 6;
        constexpr double kApart = 14;
        std::vector<Spot> probes;
        for (const auto& [away, p] : places) {
            if (probes.size() < kProbes && std::ranges::all_of(probes, [&](const Spot& other) { return distance(other, p) > kApart; })) {
                probes.push_back(p);
            }
        }
        for (const Spot& p : probes) {
            ask({static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z)), 3}, {Purpose::Kind::is_built, region, p.y, 0, 0, 0});
        }
    }
}

// ---- Vehicles ----

Spot Life::model_place(const VehicleKind& kind, const Body& b) const {
    const double ahead = kind.seat_z - kind.middle;
    const double climb = -std::tan(b.pitch * std::numbers::pi / 180);
    return {b.middle.x + b.along_x * ahead, b.middle.y + kind.seat_y + climb * ahead, b.middle.z + b.along_z * ahead};
}

void Life::order_vehicle(const Vehicle& v, bool is_new) {
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(v.kind)];
    const Bodies bodies = traffic_.bodies(v);
    const Body& b = bodies.vehicle;
    Spot& last = last_place_[v.id];
    if (!is_new && std::hypot(last.x - b.middle.x, last.z - b.middle.z) < 0.004) {
        return;  // it stands
    }
    last = b.middle;
    // What was the front of a tram that has turned back is its rear now. Its two halves are alike, so each stays in place.
    const float turned = v.backwards ? 180.0F : 0.0F, tip = v.backwards ? -1.0F : 1.0F;
    const bool swapped = v.backwards && bodies.trailer;
    const float yaw = yaw_of(b.along_x, b.along_z) + turned, pitch = static_cast<float>(b.pitch) * tip;
    ThingId rider_sits_on = v.id;
    if (!kind.looks.empty()) {
        const Spot at = model_place(kind, b);
        if (is_new) {
            orders_.models.push_back({v.id, v.look, at, yaw, pitch});  // nobody comes into the world backwards
        } else {
            orders_.steps.push_back({swapped ? v.id + 1 : v.id, at, yaw, pitch});
        }
    }
    if (bodies.trailer) {
        const Body& t = *bodies.trailer;
        const float trailer_yaw = yaw_of(t.along_x, t.along_z) + turned, trailer_pitch = static_cast<float>(t.pitch) * tip;
        if (is_new) {
            orders_.models.push_back({v.id + 1, v.trailer_look, t.middle, trailer_yaw, trailer_pitch});
        } else {
            orders_.steps.push_back({swapped ? v.id : v.id + 1, t.middle, trailer_yaw, trailer_pitch});
        }
    }
    for (std::size_t i = 0; i < kind.crew.size(); ++i) {
        const Crew& member = kind.crew[i];
        const ThingId id = v.id + 2 + static_cast<ThingId>(i);
        const std::string& text = member.types[static_cast<std::size_t>(v.crew_types[i])];
        const auto bar = text.find('|');
        const std::string type = text.substr(0, bar);
        std::string options = text.substr(bar + 1);
        if (member.role == Crew::Role::walks_ahead) {
            const double ahead = member.ahead - kind.middle, climb = -std::tan(b.pitch * std::numbers::pi / 180);
            const Spot at{b.middle.x + b.along_x * ahead + b.along_z * member.left, b.middle.y + climb * ahead, b.middle.z + b.along_z * ahead - b.along_x * member.left};
            if (is_new) {
                orders_.mobs.push_back({id, type, Mind::none, options, at, yaw});
            } else {
                orders_.steps.push_back({id, at, yaw, 0});
            }
            if (kind.looks.empty()) {
                rider_sits_on = id;
            }
        } else if (is_new) {
            options += std::format("{}ride={}", options.empty() ? "" : ";", rider_sits_on);
            orders_.mobs.push_back({id, type, Mind::none, options, b.middle, yaw});
        }
    }
}

void Life::drop_vehicle(std::size_t index) {
    const Vehicle& v = traffic_.vehicles()[index];
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(v.kind)];
    // Riders first, so that none is left standing on the road for a moment.
    for (std::size_t i = kind.crew.size(); i-- > 0;) {
        orders_.remove.push_back(v.id + 2 + static_cast<ThingId>(i));
    }
    if (!kind.trailer_looks.empty()) {
        orders_.remove.push_back(v.id + 1);
    }
    if (!kind.looks.empty()) {
        orders_.remove.push_back(v.id);
    }
    last_place_.erase(v.id);
    traffic_.remove(index);
}

void Life::run_traffic() {
    std::vector<Obstacle> obstacles = std::move(obstacles_);
    obstacles_.clear();
    for (const Watcher& w : watchers_) {
        obstacles.push_back({w.viewer.at});
    }
    for (const Passerby& w : walkers_) {
        // On a city's pavements nobody is in the way, but on the real map a turning bus may come close to the kerb.
        const Walkway& way = walkways_.all()[static_cast<std::size_t>(w.way)];
        const bool crossing = way.crossing;
        if (network_.is_real() || w.setting != Setting::city || crossing) {
            // Who drives gives way to everyone on a crossing who is a step or two from their path and comes nearer. Who
            // stands there lets them pass; else each would wait for the other for ever.
            // The same on a track; there the rear of a tram, too, cuts the corner.
            const bool on_the_road = network_.is_real() && w.waits_for < 0 && (crossing || is_on_tracks(way, w.along));
            obstacles.push_back({w.pose.at, on_the_road && w.waited <= 0 ? 1.0 : 0.0, on_the_road, w.pose.along_x, w.pose.along_z});
        }
    }
    for (const Idler& i : idlers_) {
        if (setting_at(i.at.x, i.at.z) == Setting::old_town) {
            obstacles.push_back({i.at});
        }
    }
    for (const Roamer& r : roamers_) {
        if (r.moves == Moves::walks) {
            obstacles.push_back({r.at});
        }
    }
    traffic_.step(time_, kStepSeconds, obstacles);
    for (std::size_t i = traffic_.vehicles().size(); i-- > 0;) {
        const Vehicle& v = traffic_.vehicles()[i];
        const Body b = traffic_.bodies(v).vehicle;
        const double away = nearest_viewer(b.middle.x, b.middle.z);
        const bool lost = lost_.lower_bound(v.id) != lost_.lower_bound(v.id + kIdsForVehicle);
        const double nose = b.length / 2 + 1;
        const bool off_the_edge = !is_built(b.middle.x + b.along_x * nose, b.middle.z + b.along_z * nose);
        if (lost || off_the_edge || away > kVehicleRing.gone || (v.patience > kPatience && away > kInView && !v.held && !v.urgent)) {
            drop_vehicle(i);
        } else {
            order_vehicle(v, false);
        }
    }
    for (const Watcher& w : watchers_) {
        spawn_vehicles(w, true);
        spawn_vehicles(w, false);
    }
}

// Trams by themselves: there are few of them, and among so many cars none would find a place.
void Life::spawn_vehicles(const Watcher& w, bool trams) {
    const Spot& eye = w.viewer.at;
    const auto lane_of = [&](int id) -> const Lane& { return network_.lanes()[static_cast<std::size_t>(id)]; };
    int near = 0, all = 0;
    for (const Vehicle& v : traffic_.vehicles()) {
        if ((lane_of(v.lanes.back()).way == Way::tram) != trams) {
            continue;
        }
        const Spot at = traffic_.bodies(v).vehicle.middle;
        near += away_from(w, at.x, at.z) < kVehicleRing.to ? 1 : 0;
        ++all;
    }
    double wanted = 0;
    std::vector<std::pair<double, const Stretch*>> choices;  // running total of weights
    const bool travels = w.speed() > kOnTheMove;
    const double reach = travels ? kLoaded : kVehicleRing.to;
    double possible = 0;  // the part of it where something may appear
    const RegionKey low = region_of(eye.x - reach, eye.z - reach), high = region_of(eye.x + reach, eye.z + reach);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            if (!built_.contains({rx, rz})) {
                continue;
            }
            for (const Stretch& s : network_.stretches({rx, rz})) {
                const Lane& lane = lane_of(s.lane);
                if ((lane.way == Way::tram) == trams && away_from(w, s.middle.x, s.middle.z) < kVehicleRing.to) {
                    const double here = (s.to - s.from) * (trams ? 1 / lane.trams_apart : traffic_density(lane.way));
                    wanted += here;
                    if (!travels || appears_ahead(w, s.middle)) {
                        possible += here;
                        choices.emplace_back(possible, &s);
                    }
                }
            }
        }
    }
    const int goal = std::min(trams ? limits_.trams : limits_.vehicles, static_cast<int>(wanted + 0.5)), most = trams ? limits_.all_trams : limits_.all_vehicles;
    const int tries = near >= goal ? 0 : travels ? kTriesForATraveller : near < goal / 2 ? 5 : 1;
    for (int i = 0; i < tries && near < goal && all < most; ++i) {
        const auto pick = std::ranges::lower_bound(choices, rng_.unit() * possible, {}, &std::pair<double, const Stretch*>::first);
        if (pick == choices.end()) {
            return;
        }
        const Stretch& s = *pick->second;
        const Lane& lane = lane_of(s.lane);
        const double front = rng_.range(s.from, s.to);
        const Pose nose = lane.path.at(front);
        if (!may_appear(nose.at) || (trams && !tracks_known_)) {
            continue;
        }
        // Not right behind or before another that goes the same way.
        if (trams && std::ranges::any_of(traffic_.vehicles(), [&](const Vehicle& v) {
                const Pose its = lane_of(v.lanes.back()).path.at(v.front);
                return lane_of(v.lanes.back()).way == Way::tram && distance(its.at, nose.at) < lane.trams_apart / 2 && its.along_x * nose.along_x + its.along_z * nose.along_z > 0.5;
            })) {
            continue;
        }
        double total = 0;
        std::vector<double> weights;
        for (const VehicleKind& kind : fleet_.kinds) {
            const bool slow = kind.is_long() || !kind.trailer_looks.empty();
            // There is no overtaking, so the heavy ones keep to the outer lane.
            const bool fits = kind.uses(lane.way) && !(slow && lane.number == 0 && (lane.way == Way::freeway || lane.way == Way::boulevard));
            total += fits ? kind.weight : 0;
            weights.push_back(total);
        }
        const auto kind = std::ranges::lower_bound(weights, rng_.unit() * total) - weights.begin();
        // Its rear end must not be seen appearing either, and a tram is long.
        const double length = fleet_.kinds[static_cast<std::size_t>(kind)].whole_length();
        if (!may_appear(lane.path.at(std::max(0.0, front - length)).at) || !may_appear(lane.path.at(std::max(0.0, front - length / 2)).at)) {
            continue;
        }
        if (const auto index = traffic_.place(s.lane, front, static_cast<int>(kind), next_id_)) {
            take_ids(kIdsForVehicle);
            order_vehicle(traffic_.vehicles()[*index], true);
            ++near;
            ++all;
        }
    }
}

void Life::run_parts() {
    for (std::size_t i = 0; i < parts_.size(); ++i) {
        Scene scene(*this, i);
        parts_[i]->step(scene);
    }
}

int Life::people_in_parts() const {
    int count = at_work_;
    for (const auto& part : parts_) {
        count += part->people();
    }
    return count;
}

// ---- What a part can do ----

Scene::Scene(Life& life, std::size_t part)
    : time(life.time_), seconds(Life::kStepSeconds), hour(life.hour_), raining(life.raining_), viewers(life.viewers_), network(life.network_), walkways(life.walkways_), fleet(life.fleet_),
      limits(life.limits_), traffic(life.traffic_), orders(life.orders_), life_(life), part_(part) {}

ThingId Scene::take_ids(ThingId count) { return life_.take_ids(count); }
bool Scene::lost(ThingId id) const { return life_.lost_.contains(id); }
bool Scene::is_built(double x, double z) const { return life_.is_built(x, z); }
bool Scene::may_appear(const Spot& at) const { return life_.may_appear(at); }
double Scene::nearest_viewer(double x, double z) const { return life_.nearest_viewer(x, z); }
Setting Scene::setting_at(double x, double z) const { return life_.setting_at(x, z); }
int Scene::close_walkway(int way, double from, double to) { return life_.close_walkway(way, from, to); }
std::optional<Passerby> Scene::take_walker(int way, double from, double to) {
    auto& all = life_.walkers_;
    const auto found = std::ranges::find_if(all, [&](const Passerby& w) {
        return w.way == way && w.along > from && w.along < to && w.stroller.followers.empty() && w.waits_for < 0 && w.pause <= 0 && w.waited == 0 && !walkways.all()[static_cast<std::size_t>(way)].crossing;
    });
    if (found == all.end()) {
        return std::nullopt;
    }
    Passerby taken = std::move(*found);
    all.erase(found);
    return taken;
}

bool Scene::give_walker(const Passerby& walker) {
    const auto close = [&](const Passerby& other) { return std::hypot(other.pose.at.x - walker.pose.at.x, other.pose.at.z - walker.pose.at.z) < 1 && std::abs(other.pose.at.y - walker.pose.at.y) < 2; };
    if (life_.is_shut(walker.way, -1e9, walker.along) || std::ranges::any_of(life_.walkers_, close) || life_.is_among_vehicles(walker)) {
        return false;
    }
    life_.walkers_.push_back(walker);
    return true;
}

void Scene::reopen_walkway(int closure) { life_.closed_ways_.erase(closure); }
bool Scene::someone_in(int way, double from, double to) const { return life_.someone_in(way, from, to); }
void Scene::obstacle(const Spot& at) { life_.obstacles_.push_back({at}); }
void Scene::ask(const GroundQuestion& question, int tag) { life_.ask(question, {Life::Purpose::Kind::part, {}, 0, 0, part_, tag}); }

// Parts come before those who only walk by: these make room, as they leave and are not replaced.
bool Scene::room_for_people(const Spot& at) const {
    const int most = std::min(life_.limits_.people, life_.limits_.all_people);
    return life_.people_in_parts() < most && life_.people_near(at, kWalkerRing.gone) + life_.people_in_parts() < most * 5 / 4;
}

std::optional<ThingId> Scene::add_vehicle(int lane, double front, std::string_view kind) {
    const auto found = std::ranges::find(life_.fleet_.kinds, kind, &VehicleKind::name);
    // A few more than the limit, so that ordinary cars cannot keep a fire engine out.
    constexpr int kReserve = 12;
    if (found == life_.fleet_.kinds.end() || static_cast<int>(life_.traffic_.vehicles().size()) >= life_.limits_.all_vehicles + life_.limits_.all_trams + kReserve) {
        return std::nullopt;
    }
    const auto index = life_.traffic_.place(lane, front, static_cast<int>(found - life_.fleet_.kinds.begin()), life_.next_id_);
    if (!index) {
        return std::nullopt;
    }
    const ThingId id = life_.take_ids(kIdsForVehicle);
    life_.order_vehicle(life_.traffic_.vehicles()[*index], true);
    return id;
}

void Life::run_signals() {
    constexpr double kReach = 90;
    std::set<int> near;
    for (const Watcher& w : watchers_) {
        const Spot& eye = w.viewer.at;
        for (const double ox : {-kReach, kReach}) {
            for (const double oz : {-kReach, kReach}) {
                const RegionKey region = region_of(eye.x + ox, eye.z + oz);
                if (!built_.contains(region)) {
                    continue;
                }
                for (const int id : network_.junctions_in(region)) {
                    const Junction& j = network_.junctions()[static_cast<std::size_t>(id)];
                    if (j.signals && distance(j.at, eye) < kReach) {
                        near.insert(id);
                    }
                }
            }
        }
    }
    for (auto it = signals_.begin(); it != signals_.end();) {
        if (!near.contains(it->first) || lost_.contains(it->second.second)) {
            orders_.remove.push_back(it->second.second);
            it = signals_.erase(it);
        } else {
            ++it;
        }
    }
    for (const int id : near) {
        const Junction& j = network_.junctions()[static_cast<std::size_t>(id)];
        const int phase = j.phase(time_);
        auto [shown, is_new] = signals_.try_emplace(id, -1, 0);
        if (shown->second.first == phase) {
            continue;
        }
        if (shown->second.second != 0) {
            orders_.remove.push_back(shown->second.second);
        }
        const std::uint16_t model = fleet_.signals.models[j.boulevard_ns][j.boulevard_ew][phase];
        shown->second = {phase, 0};
        if (model != 0xffff) {
            shown->second.second = take_ids(1);
            orders_.models.push_back({shown->second.second, model, {j.at.x, j.at.y - 1, j.at.z}, 0, 0});
        }
    }
    std::erase(orders_.remove, 0U);
}

void Life::run_parking() {
    using namespace streets;
    for (const RegionKey& region : built_) {
        const auto site = network_.atlas().city(region.first, region.second);
        if (!site || Network::is_old_town(region) || !with_car_parks_.insert(region).second) {
            continue;
        }
        const double x0 = region.first * region_size, z0 = region.second * region_size;
        for (int i = 0; i + 1 < count; ++i) {
            for (int k = 0; k + 1 < count; ++k) {
                car_parks_.push_back({x0 + block_starts(line(i)), z0 + block_starts(line(k)), x0 + block_ends(line(i)), z0 + block_ends(line(k)), site->ground + 1.0, CarPark::State::unknown, 0, 0, {}, false});
            }
        }
    }
    int parked = 0;
    for (const CarPark& park : car_parks_) {
        parked += static_cast<int>(park.cars.size());
    }
    for (std::size_t i = 0; i < car_parks_.size(); ++i) {
        CarPark& park = car_parks_[i];
        const double away = nearest_viewer((park.x0 + park.x1) / 2, (park.z0 + park.z1) / 2);
        if (park.filled && (away > kStillRing.gone || std::ranges::any_of(park.cars, [&](ThingId id) { return lost_.contains(id); }))) {
            orders_.remove.insert(orders_.remove.end(), park.cars.begin(), park.cars.end());
            park.cars.clear();
            park.filled = false;
        }
        if (away > kStillRing.to || park.filled) {
            continue;
        }
        if (park.state == CarPark::State::unknown) {
            park.state = CarPark::State::asked;
            const int x = static_cast<int>(park.x0) + bay_first_x, z = static_cast<int>(park.z0) + bay_first_z, y = static_cast<int>(park.y);
            const Purpose purpose{Purpose::Kind::car_park, {}, 0, 0, i, 0};
            for (int n = 0; n < 3; ++n) {
                Purpose mine = purpose;
                mine.member = n;
                ask({x + n * bay_every_x / 2, y, z + 1, 1}, mine);
            }
        } else if (park.state == CarPark::State::yes) {
            park.filled = true;
            static constexpr double kBusy = 0.6;
            for (double z = park.z0 + bay_first_z; z <= park.z1 - 6; z += bay_every_z) {
                for (double x = park.x0 + bay_first_x; x + bay_every_x <= park.x1 - 3; x += bay_every_x) {
                    // The way in from the street stays free.
                    if (!rng_.chance(kBusy) || parked >= limits_.all_parked || static_cast<int>(park.cars.size()) >= limits_.parked) {
                        continue;
                    }
                    static constexpr std::array<std::size_t, 7> kParks{0, 0, 1, 1, 2, 3, 11};  // saloon, hatchback, suv, sports car, pickup
                    const VehicleKind& kind = fleet_.kinds[rng_.of(kParks)];
                    const ThingId id = take_ids(1);
                    const float yaw = rng_.chance(0.5) ? 0.0f : 180.0f;
                    orders_.models.push_back({id, rng_.of(kind.looks), {x + bay_every_x / 2.0 + centre, park.y, z + bay_length / 2.0}, yaw, 0});
                    park.cars.push_back(id);
                    ++parked;
                }
            }
        }
    }
}

// ---- People on their way ----

int Life::people_near(const Spot& at, double reach) const {
    int count = 0;
    for (const Passerby& w : walkers_) {
        count += distance(w.pose.at, at) < reach ? 1 : 0;
    }
    for (const Idler& i : idlers_) {
        count += distance(i.at, at) < reach ? 1 : 0;
    }
    for (const Roamer& r : roamers_) {
        count += r.people && distance(r.at, at) < reach ? 1 : 0;
    }
    return count;
}

int Life::trams_near(const Spot& at, double reach) const {
    return static_cast<int>(std::ranges::count_if(traffic_.vehicles(), [&](const Vehicle& v) {
        return network_.lanes()[static_cast<std::size_t>(v.lanes.back())].way == Way::tram && distance(traffic_.bodies(v).vehicle.middle, at) < reach;
    }));
}

int Life::vehicles_near(const Spot& at, double reach) const {
    return static_cast<int>(std::ranges::count_if(traffic_.vehicles(), [&](const Vehicle& v) { return distance(traffic_.bodies(v).vehicle.middle, at) < reach; }));
}

int Life::animals_near(const Spot& at, double reach) const {
    return static_cast<int>(std::ranges::count_if(roamers_, [&](const Roamer& r) { return !r.people && distance(r.at, at) < reach; }));
}

bool Life::room_for_people(const Watcher& w) const {
    const auto roaming = std::ranges::count_if(roamers_, &Roamer::people);
    return people_near(w.viewer.at, kWalkerRing.gone) + people_in_parts() < limits_.people &&
           static_cast<int>(walkers_.size() + idlers_.size()) + static_cast<int>(roaming) + people_in_parts() < limits_.all_people;
}

Stroller Life::pick_someone(Setting setting, const Spot& at) {
    Stroller who = pick_stroller(setting, network_.is_real() ? Climate::mild : network_.atlas().climate(at.x, at.z), rng_);
    while (network_.is_real() && who.who.type == "villager") {  // Melbourne has none
        who = pick_stroller(setting, Climate::mild, rng_);
    }
    return who;
}

// People wanted for each block of pavement: crowds in the middle of a city, quiet at its edge.
double Life::walker_density(const Walkway& way, const Spot& at) const {
    if (way.density > 0) {
        return way.density;
    }
    if (way.setting == Setting::old_town) {
        return 1 / 7.0;
    }
    const RegionKey region = region_of(at.x, at.z);
    if (way.setting == Setting::city) {
        const auto site = network_.atlas().city(region.first, region.second);
        const double out = site ? std::max(std::abs(at.x - site->x), std::abs(at.z - site->z)) : 1e9;
        return lerp(1 / 4.5, 1 / 16.0, clamp01((out - 110) / 90));
    }
    const auto village = network_.atlas().village(region.first, region.second);
    return village && std::hypot(at.x - village->x, at.z - village->z) < 80 ? 1 / 12.0 : 1 / 55.0;
}

// Does nobody who drives reach this crossing within so many seconds?
bool Life::road_is_clear(const Walkway& crossing, double seconds) const {
    const Spot middle = crossing.path.at(crossing.path.length() / 2).at;
    const double half = crossing.path.length() / 2;
    return std::ranges::none_of(traffic_.vehicles(), [&](const Vehicle& v) {
        const Body b = traffic_.bodies(v).vehicle;
        const double dx = middle.x - b.middle.x, dz = middle.z - b.middle.z, away = std::hypot(dx, dz) - half - b.length / 2;
        if (std::abs(middle.y - b.middle.y) > 4) {
            return false;
        }
        return away < 1 || (v.speed > 0.3 && dx * b.along_x + dz * b.along_z > 0 && away < v.speed * seconds + 2);
    });
}

// Does a tram come to where this piece of a way runs over the track, or stand there, or wait for nothing but people?
bool Life::tram_is_near(const Walkway& way, double from, double to) const {
    constexpr double kSeconds = 4, kWaits = 2, kSets = 5, kBeside = 4.5;
    const Spot at = way.path.at((std::max(from, 0.0) + std::min(to, way.path.length())) / 2).at;
    return std::ranges::any_of(traffic_.vehicles(), [&](const Vehicle& v) {
        if (!traffic_.is_tram(v)) {
            return false;
        }
        const Body b = traffic_.bodies(v).vehicle;
        const double dx = at.x - b.middle.x, dz = at.z - b.middle.z, before = dx * b.along_x + dz * b.along_z - b.length / 2;
        if (std::abs(at.y - b.middle.y) > 4 || std::abs(-dx * b.along_z + dz * b.along_x) > kBeside || before < -b.length - 1) {
            return false;
        }
        return before < 1 || (v.speed > 0.3 && before < v.speed * kSeconds + 3) || (v.for_people > kWaits && before < kSets + (to - from) / 2);
    });
}

// Somebody on the track, close to a tram that waits for them or drives on: they step aside. Their way may lead right through the
// tram, and then both would wait for ever.
std::optional<Spot> Life::out_of_the_way(const Passerby& w) const {
    constexpr double kWaits = 2, kGivesUp = 3;
    const Walkway& way = walkways_.all()[static_cast<std::size_t>(w.way)];
    if (!way.crossing && !is_on_tracks(way, w.along)) {
        return std::nullopt;
    }
    for (const Vehicle& v : traffic_.vehicles()) {
        if (!traffic_.is_tram(v) || (v.for_people < kWaits && v.speed < 0.05)) {
            continue;
        }
        if (const auto next = step_aside(traffic_.bodies(v).vehicle, w.pose, v.for_people < kWaits + kGivesUp, w.stroller.pace * 1.7 * kStepSeconds)) {
            return next;
        }
    }
    return std::nullopt;
}

bool Life::is_on_tracks(const Walkway& way, double along) {
    return std::ranges::any_of(way.over_tracks, [&](const auto& tracks) { return along >= tracks.first && along <= tracks.second; });
}

bool Life::enters_tracks(const Walkway& way, double before, double next) const {
    return std::ranges::any_of(way.over_tracks, [&](const auto& tracks) {
        const auto& [from, to] = tracks;
        return next > from && next < to && !(before > from && before < to) && tram_is_near(way, from, to);
    });
}

// Somebody drives on as soon as those who are on this crossing are gone, and has waited for that long enough.
bool Life::holds_up_somebody(const Walkway& crossing) const {
    constexpr double kLongEnough = 4, kReach = 4;
    return std::ranges::any_of(traffic_.vehicles(), [&](const Vehicle& v) {
        if (v.for_people < kLongEnough) {
            return false;
        }
        Body b = traffic_.bodies(v).vehicle;
        b.middle.x += b.along_x * kReach / 2;
        b.middle.z += b.along_z * kReach / 2;
        b.length += kReach;
        if (distance(b.middle, crossing.path.at(crossing.path.length() / 2).at) > crossing.path.length() / 2 + b.length) {
            return false;
        }
        for (double s = 0; s <= crossing.path.length(); s += 0.5) {
            const Pose p = crossing.path.at(s);
            if (touch(b, Body{p.at, p.along_x, p.along_z, 0, 0.8, 0.8})) {
                return true;
            }
        }
        return false;
    });
}

const Part* Life::part(std::string_view name) const {
    const auto found = std::ranges::find_if(parts_, [&](const std::unique_ptr<Part>& p) { return p->name() == name; });
    return found == parts_.end() ? nullptr : found->get();
}

int Life::close_walkway(int way, double from, double to) {
    closed_ways_[next_closed_way_] = {way, from, to};
    return next_closed_way_++;
}

// Would this step lead into a closed piece? Whoever is in one already may walk on and out of it, either way.
bool Life::is_shut(int way, double before, double next) const {
    return std::ranges::any_of(closed_ways_, [&](const auto& closed) {
        const auto& [its, from, to] = closed.second;
        return its == way && next > from && next < to && !(before > from && before < to);
    });
}

bool Life::someone_in(int way, double from, double to) const {
    constexpr double kBehind = 3;  // where their dogs may be
    return std::ranges::any_of(walkers_, [&](const Passerby& w) {
        const double tail = w.stroller.followers.empty() ? 0 : kBehind * w.direction;
        return w.way == way && std::max(w.along, w.along - tail) > from && std::min(w.along, w.along - tail) < to;
    });
}

// Where they really walk, which on the real map is to one side of the path; see order_walker. Else they clip whatever ends just there.
Body Life::walking_body(const Passerby& w, double along, double size) const {
    const Walkway& way = walkways_.all()[static_cast<std::size_t>(w.way)];
    const Pose there = way.path.at(std::clamp(along, 0.0, way.path.length()));
    Body body{there.at, there.along_x, there.along_z, 0, size, size};
    if (network_.is_real() && !way.narrow) {
        body.middle.x -= there.along_z * w.direction * w.aside;
        body.middle.z += there.along_x * w.direction * w.aside;
    }
    return body;
}

// Where somebody gets to who wants to take this step: past whatever vehicle stands there, or nowhere.
Spot Life::round_vehicles(const Spot& from, const Spot& to) const {
    // From the side of a vehicle to somebody beside it; less than nothing inside it.
    const auto gap_to = [](const Body& b, const Spot& p) {
        const double ox = p.x - b.middle.x, oz = p.z - b.middle.z;
        const double ahead = std::abs(ox * b.along_x + oz * b.along_z) - b.length / 2, beside = std::abs(-ox * b.along_z + oz * b.along_x) - b.width / 2;
        return ahead > 0 && beside > 0 ? std::hypot(ahead, beside) : std::max(ahead, beside);
    };
    constexpr double kSize = 0.4, kMargin = 0.06, kNear = 16, kNextMoment = 0.3;
    const double dx = to.x - from.x, dz = to.z - from.z, step = std::hypot(dx, dz);
    if (step < 1e-6) {
        return to;
    }
    std::vector<Body> near;
    for (const Vehicle& v : traffic_.vehicles()) {
        const Bodies b = traffic_.bodies(v);
        for (Body body : {b.vehicle, b.trailer.value_or(b.vehicle)}) {
            if (distance(body.middle, from) < kNear) {
                const double farther = v.speed * kNextMoment;
                body.middle.x += body.along_x * farther / 2;
                body.middle.z += body.along_z * farther / 2;
                body.length += farther;
                near.push_back(body);
            }
        }
    }
    // Whoever is too near already, perhaps only because they turned, may still get away from it, but not come nearer.
    const auto is_free = [&](const Spot& at, double x, double z) {
        const Body me{at, x / step, z / step, 0, kSize, kSize}, before{from, x / step, z / step, 0, kSize, kSize};
        return std::ranges::none_of(near, [&](const Body& b) { return touch(b, me, kMargin) && !(touch(b, before, kMargin) && gap_to(b, at) > gap_to(b, from)); });
    };
    if (is_free(to, dx, dz)) {
        return to;
    }
    for (const double degrees : {35.0, -35.0, 70.0, -70.0, 105.0, -105.0}) {
        const double angle = degrees * std::numbers::pi / 180, c = std::cos(angle), s = std::sin(angle);
        const double x = dx * c - dz * s, z = dx * s + dz * c;
        const Spot there{from.x + x, to.y, from.z + z};
        if (is_free(there, x, z)) {
            return there;
        }
    }
    return from;
}

void Life::advance(Passerby& w) {
    const Walkway& way = walkways_.all()[static_cast<std::size_t>(w.way)];
    const auto stand = [&] { w.waited += kStepSeconds; };
    const bool in_the_way = is_shut(w.way, -1e9, w.along);  // before a train: no time to stand about
    if (w.pause > 0 && !in_the_way) {
        w.pause -= kStepSeconds;
        return;
    }
    if (w.waits_for >= 0) {
        // At the kerb: go when the traffic has just been stopped.
        const Walkway& crossing = walkways_.all()[static_cast<std::size_t>(w.waits_for)];
        // Not everyone sets off in the same moment.
        const double hesitates = static_cast<double>(w.id % 11) * 0.25;
        bool may_go = false;
        if (!in_the_way && std::ranges::any_of(closed_ways_, [&](const auto& closed) { return closed.second.way == w.waits_for; })) {
            // Not before the gates are open again.
        } else if (crossing.junction >= 0) {
            const Junction& j = network_.junctions()[static_cast<std::size_t>(crossing.junction)];
            const int phase = j.phase(time_);
            const bool stopped = lamp_for(phase, crossing.crosses_north_south) == Lamp::red && lamp_for(phase, !crossing.crosses_north_south) == Lamp::green;
            // The real streets can be so wide that it takes most of the time there is.
            const double needed = std::clamp(crossing.path.length() / (w.stroller.pace * 1.5), 6.0, kPhaseSeconds[0] - 4);
            may_go = stopped && j.left_in_phase(time_) >= needed && j.left_in_phase(time_) <= kPhaseSeconds[0] - hesitates;
        } else {
            may_go = w.waited >= 0.5 + hesitates / 2 && road_is_clear(crossing, w.waited > 25 ? 2 : 4);
        }
        constexpr double kFairToThem = 120;  // nobody waits for ever for others who wait
        if (may_go && network_.is_real() && w.waited < kFairToThem) {
            may_go = !holds_up_somebody(crossing) && std::ranges::none_of(crossing.over_tracks, [&](const auto& tracks) { return tram_is_near(crossing, tracks.first, tracks.second); });
        }
        if (!may_go) {
            stand();
            return;
        }
        w.way = w.waits_for;
        w.along = w.arrives_at;
        w.direction = w.along > 0 ? -1 : 1;
        w.waits_for = -1;
        w.waited = 0;
        return;
    }
    const double pace = std::min(w.stroller.pace, w.held_up) * (way.crossing ? 1.5 : 1);  // brisk across the road
    const double next = w.along + w.direction * pace * kStepSeconds;
    if (is_shut(w.way, w.along, next)) {
        stand();
        return;
    }
    if (!way.crossing && enters_tracks(way, w.along, next)) {
        constexpr double kLosesPatience = 40;
        stand();
        if (w.waited > kLosesPatience) {
            w.direction = -w.direction;
            w.waited = 0;
        }
        return;
    }
    if (way.crossing || network_.is_real() || w.setting != Setting::city) {
        // Do not walk into a vehicle that stands in the way, unless it has stood there for long.
        const auto body_at = [&](double along, double size) { return walking_body(w, along, size); };
        const Body me = body_at(next + w.direction * 0.9, 0.5);
        const double ahead_x = me.along_x, ahead_z = me.along_z;
        const bool blocked = std::ranges::any_of(traffic_.vehicles(), [&](const Vehicle& v) {
            Bodies b = traffic_.bodies(v);
            if (way.crossing && network_.is_real() && v.speed > 0.3) {
                // It will be a little farther on when they get there.
                const double farther = v.speed * 0.6;
                b.vehicle.middle.x += b.vehicle.along_x * farther / 2;
                b.vehicle.middle.z += b.vehicle.along_z * farther / 2;
                b.vehicle.length += farther;
            }
            if (distance(b.vehicle.middle, me.middle) >= 20) {
                return false;
            }
            // Whoever is touched by it already, however that came about, may always walk away from it.
            const Body here{w.pose.at, ahead_x, ahead_z, 0, 0.4, 0.4};
            const auto meets = [&](const Body& body) {
                return touch(body, me, 0.2) && !(network_.is_real() && touch(body, here) && distance(body.middle, me.middle) > distance(body.middle, here.middle));
            };
            return meets(b.vehicle) || (b.trailer && meets(*b.trailer));
        });
        // Once it has lost patience it squeezes past, all the way.
        if (blocked) {
            stand();
            if (w.waited < 8) {
                return;
            }
            // Between two that wait in a queue there may be just room enough. Whoever kept their distance there would hold up
            // those two, and they the junction, and everybody would wait for ever.
            const auto fits = [&](double along) {
                const Body slim = body_at(along, 0.4);
                return std::ranges::none_of(traffic_.vehicles(), [&](const Vehicle& v) {
                    const Bodies b = traffic_.bodies(v);
                    const double margin = v.speed > 0 ? 1.5 : 0.04;
                    return distance(b.vehicle.middle, slim.middle) < 20 && (touch(b.vehicle, slim, margin) || (b.trailer && touch(*b.trailer, slim, margin)));
                });
            };
            if (network_.is_real() && way.crossing && fits(next) && fits(next + w.direction * 0.45) && fits(next + w.direction * 0.9)) {
                w.along = std::clamp(next, 0.0, way.path.length());
                return;
            }
            if (network_.is_real()) {  // there is always another way
                // Who turns round walks on the other side of the path from now on; not if a vehicle stands just there.
                w.direction = -w.direction;
                if (way.crossing && !fits(w.along)) {
                    w.aside = -w.aside;  // so they keep to where they are: on the other side stands the vehicle
                }
                w.waited = 0;
                return;
            }
        } else {
            w.waited = 0;
        }
    }
    const double before = w.along;
    const auto take = [&](const Walkway::Link& link) {
        const Walkway& onto = walkways_.all()[static_cast<std::size_t>(link.walkway)];
        if (onto.crossing) {
            if (network_.is_real()) {
                const auto place = walkways_.waiting_place(w.way, w.along, w.direction, w.aside, static_cast<int>(w.id % 5));
                if (!place) {
                    return false;  // only tracks and lanes here, so nobody can wait for this one
                }
                w.waits_at = *place;
            }
            w.waits_for = link.walkway;
            w.arrives_at = link.at;
            return true;
        }
        if (!way.crossing && enters_tracks(onto, -2, link.at) && !is_on_tracks(way, w.along)) {
            return false;
        }
        w.way = link.walkway;
        w.along = link.at;
        w.direction = link.at < 1 ? 1 : link.at > onto.path.length() - 1 ? -1 : rng_.chance(0.5) ? 1 : -1;
        return true;
    };
    if (next >= 0 && next <= way.path.length()) {
        w.along = next;
        const bool on_tracks = std::ranges::any_of(way.over_tracks, [&](const auto& tracks) { return next > tracks.first - 1 && next < tracks.second + 1; });
        if (!way.crossing && rng_.chance(0.0015) && !in_the_way && !on_tracks) {
            w.pause = rng_.range(2, 7);
        }
        for (const Walkway::Branch& branch : way.branches) {
            if ((branch.at - before) * w.direction > 0 && (branch.at - next) * w.direction <= 0 && rng_.chance(0.25) && !is_shut(branch.onto.walkway, -1e9, branch.onto.at)) {
                take(branch.onto);
                break;
            }
        }
        return;
    }
    // At the end of this way: go on along another, or turn round.
    const auto& links = next < 0 ? way.from_start : way.from_end;
    if (links.empty()) {
        w.direction = -w.direction;
        w.along = std::clamp(next, 0.0, way.path.length());
        return;
    }
    const Walkway::Link& link = rng_.of(links);
    if (is_shut(link.walkway, -1e9, link.at) && !in_the_way) {  // the gates may shut in the end of one way and the beginning of the next
        stand();
        return;
    }
    if (!take(link)) {
        w.direction = -w.direction;
    }
}

void Life::order_walker(Passerby& w, bool is_new) {
    const Walkway& way = walkways_.all()[static_cast<std::size_t>(w.way)];
    Pose pose = way.path.at(w.along);
    pose.along_x *= w.direction;
    pose.along_z *= w.direction;
    if (w.waits_for >= 0 && network_.is_real()) {
        pose.at = w.waits_at;
    } else if (w.waits_for >= 0) {
        // Those who wait at the kerb stand beside each other.
        const double angle = static_cast<double>(w.id) * 2.4, away = 0.25 + static_cast<double>(w.id % 5) * 0.2;
        pose.at.x += std::cos(angle) * away;
        pose.at.z += std::sin(angle) * away;
    }
    // Never jump sideways: glide to the place where it should be.
    const double aside = way.narrow ? 0 : w.aside;
    Spot goal{pose.at.x - pose.along_z * aside, pose.at.y, pose.at.z + pose.along_x * aside};
    if (w.waits_for >= 0 && network_.is_real()) {
        goal = w.waits_at;
    }
    if (!is_new) {
        if (network_.is_real()) {
            goal = out_of_the_way(w).value_or(goal);
        }
        const double away = distance(goal, w.pose.at);
        const double most = w.stroller.pace * 1.7 * kStepSeconds;
        if (away > most) {
            const double t = most / away;
            goal = {lerp(w.pose.at.x, goal.x, t), goal.y, lerp(w.pose.at.z, goal.z, t)};
        }
        if (network_.is_real()) {
            goal = round_vehicles(w.pose.at, goal);
        }
        if (distance(goal, w.pose.at) < 0.004) {
            return;
        }
        if (away > 0.02) {
            pose.along_x = (goal.x - w.pose.at.x) / distance(goal, w.pose.at);
            pose.along_z = (goal.z - w.pose.at.z) / distance(goal, w.pose.at);
        }
    }
    pose.at = goal;
    w.pose = pose;
    const float yaw = yaw_of(pose.along_x, pose.along_z);
    const std::size_t followers = w.stroller.followers.size();
    if (is_new) {
        orders_.mobs.push_back({w.id, w.stroller.who.type, Mind::none, w.stroller.who.options, pose.at, yaw});
        for (std::size_t i = 0; i < followers; ++i) {
            const Being& animal = w.stroller.followers[i];
            orders_.mobs.push_back({w.id + 1 + static_cast<ThingId>(i), animal.type, Mind::none, animal.options, pose.at, yaw});
        }
    } else {
        orders_.steps.push_back({w.id, pose.at, yaw, 0});
    }
    if (followers == 0) {
        return;
    }
    // Animals walk where their owner walked before them.
    w.trail.push_back(pose);
    std::size_t oldest = w.trail.size() - 1;
    double behind = 0;
    for (std::size_t i = 0; i < followers; ++i) {
        const double gap = kFollowGap * static_cast<double>(i + 1);
        while (oldest > 0 && behind < gap) {
            behind += distance(w.trail[oldest].at, w.trail[oldest - 1].at);
            --oldest;
        }
        const Pose& p = w.trail[oldest];
        if (!is_new && behind >= gap) {
            orders_.steps.push_back({w.id + 1 + static_cast<ThingId>(i), p.at, yaw_of(p.along_x, p.along_z), 0});
        }
    }
    if (oldest > 40) {
        w.trail.erase(w.trail.begin(), w.trail.begin() + static_cast<std::ptrdiff_t>(oldest - 10));
    }
}

void Life::run_walkers() {
    // Who walks close behind a slower one slows down too.
    std::vector<std::tuple<int, int, double, std::size_t>> in_line;  // way, direction, how far, who
    for (std::size_t i = 0; i < walkers_.size(); ++i) {
        Passerby& w = walkers_[i];
        w.held_up = 1e9;
        if (w.waits_for < 0 && w.pause <= 0) {
            in_line.emplace_back(w.way, w.direction, w.along * w.direction, i);
        }
    }
    std::ranges::sort(in_line);
    for (std::size_t i = 0; i + 1 < in_line.size(); ++i) {
        const auto& [way, direction, along, who] = in_line[i];
        const auto& [next_way, next_direction, next_along, next] = in_line[i + 1];
        if (way == next_way && direction == next_direction && next_along - along < kElbowRoom) {
            walkers_[who].held_up = walkers_[next].stroller.pace * 0.9;
        }
    }
    for (std::size_t i = walkers_.size(); i-- > 0;) {
        Passerby& w = walkers_[i];
        const ThingId last = w.id + static_cast<ThingId>(w.stroller.followers.size());
        const bool lost = lost_.lower_bound(w.id) != lost_.upper_bound(last);
        if (lost || nearest_viewer(w.pose.at.x, w.pose.at.z) > kWalkerRing.gone || !is_built(w.pose.at.x, w.pose.at.z)) {
            for (ThingId id = w.id; id <= last; ++id) {
                orders_.remove.push_back(id);
            }
            walkers_.erase(walkers_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        advance(w);
        order_walker(w, false);
    }
    for (const Watcher& w : watchers_) {
        spawn_walkers(w);
    }
}

void Life::spawn_walkers(const Watcher& watcher) {
    const Spot& eye = watcher.viewer.at;
    const auto near = static_cast<int>(std::ranges::count_if(walkers_, [&](const Passerby& w) { return away_from(watcher, w.pose.at.x, w.pose.at.z) < kWalkerRing.to; }));
    double wanted = 0;
    std::vector<std::pair<double, const Stretch*>> choices;
    const bool travels = watcher.speed() > kOnTheMove;
    const double reach = travels ? kLoaded : kWalkerRing.to;
    double possible = 0;
    const RegionKey low = region_of(eye.x - reach, eye.z - reach), high = region_of(eye.x + reach, eye.z + reach);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            if (!built_.contains({rx, rz})) {
                continue;
            }
            for (const Stretch& s : walkways_.stretches({rx, rz})) {
                if (away_from(watcher, s.middle.x, s.middle.z) < kWalkerRing.to) {
                    const double here = (s.to - s.from) * walker_density(walkways_.all()[static_cast<std::size_t>(s.lane)], s.middle) * limits_.crowding / 100;
                    wanted += here;
                    if (!travels || appears_ahead(watcher, s.middle)) {
                        possible += here;
                        choices.emplace_back(possible, &s);
                    }
                }
            }
        }
    }
    const int goal = static_cast<int>(wanted + 0.5);
    const int tries = near >= goal ? 0 : travels ? kTriesForATraveller : near < goal / 2 ? 6 : 2;
    for (int i = 0; i < tries && near + i < goal && room_for_people(watcher); ++i) {
        const auto pick = std::ranges::lower_bound(choices, rng_.unit() * possible, {}, &std::pair<double, const Stretch*>::first);
        if (pick == choices.end()) {
            return;
        }
        const Stretch& s = *pick->second;
        const Walkway& way = walkways_.all()[static_cast<std::size_t>(s.lane)];
        Passerby w;
        w.along = rng_.range(s.from, s.to);
        const Pose pose = way.path.at(w.along);
        if (!may_appear(pose.at) || is_shut(s.lane, -1e9, w.along)) {
            continue;
        }
        w.stroller = pick_someone(way.setting, pose.at);
        w.setting = way.setting;
        w.way = s.lane;
        w.direction = rng_.chance(0.5) ? 1 : -1;
        w.aside = way.setting == Setting::country ? 0 : kKerbSide * rng_.range(0.12, 0.42);  // people keep to the same side as traffic
        if (network_.is_real() && is_among_vehicles(w)) {
            continue;
        }
        w.id = take_ids(1 + static_cast<ThingId>(w.stroller.followers.size()));
        order_walker(w, true);
        walkers_.push_back(std::move(w));
    }
}

// Nobody appears where a vehicle is, nor on a crossing that one is just coming to.
bool Life::is_among_vehicles(const Passerby& w) const {
    constexpr double kSize = 0.4, kMargin = 0.2, kStepAside = 1.5, kComesNear = 10;
    const bool crossing = walkways_.all()[static_cast<std::size_t>(w.way)].crossing;
    const Body me = walking_body(w, w.along, kSize);
    if (crossing && traffic_.someone_drives_near(me.middle, kComesNear)) {
        return true;
    }
    return std::ranges::any_of(traffic_.vehicles(), [&](const Vehicle& v) {
        const Bodies b = traffic_.bodies(v);
        const double margin = crossing ? kStepAside : kMargin;
        return touch(b.vehicle, me, margin) || (b.trailer && touch(*b.trailer, me, margin));
    });
}

// ---- People in squares ----

// Finds the squares near the players and asks for their ground, a few hundred cells at a time.
void Life::run_commons() {
    const auto offer = [&](int key, const Spot& middle, int x0, int z0, int width, int depth, double y, double cells_each) {
        if (nearest_viewer(middle.x, middle.z) < kCommonsKept - 10 && !commons_.contains(key)) {
            const Commons empty(x0, z0, width, depth, static_cast<int>(std::lround(y)));
            commons_.emplace(key, Common{empty, empty, false, cells_each, 0, 0, false, 0, middle});
        }
    };
    if (steps_ % 10 == 0) {
        for (const RegionKey& region : built_) {
            const double rx = region.first * region_size, rz = region.second * region_size;
            if (nearest_viewer(rx + region_size / 2.0, rz + region_size / 2.0) > region_size) {
                continue;
            }
            // Regions are numbered as far as anyone will travel; 64 places in each.
            if (network_.is_real()) {
                if (const WalkPlan* plan = network_.walks(region)) {
                    for (const WalkPlan::Square& q : plan->squares) {
                        const Spot middle{q.x0 + q.width / 2.0, static_cast<double>(q.y), q.z0 + q.depth / 2.0};
                        if (nearest_viewer(middle.x, middle.z) < kCommonsKept - 10) {
                            const auto [known, is_new] = square_keys_.try_emplace(&q, static_cast<int>(square_keys_.size()));
                            squares_[known->second] = &q;
                            offer(known->second, middle, q.x0, q.z0, q.width, q.depth, middle.y, q.cells_each);
                        }
                    }
                }
                continue;
            }
            const int number = static_cast<int>((static_cast<unsigned>(region.first + 2048) * 4096U + static_cast<unsigned>(region.second + 2048)) * 64U);
            if (Network::is_old_town(region)) {
                const Spot market{old_town::market_x, expected_ground(old_town::market_x, old_town::market_z), old_town::market_z};
                offer(number, market, static_cast<int>(market.x) - kMarketSquare / 2, static_cast<int>(market.z) - kMarketSquare / 2, kMarketSquare, kMarketSquare, market.y, kSquare);
                continue;
            }
            const auto site = network_.atlas().city(region.first, region.second);
            if (!site) {
                continue;
            }
            using namespace streets;
            for (int i = 0; i + 1 < count; ++i) {
                for (int k = 0; k + 1 < count; ++k) {
                    const int x0 = static_cast<int>(rx) + block_starts(line(i)), x1 = static_cast<int>(rx) + block_ends(line(i));
                    const int z0 = static_cast<int>(rz) + block_starts(line(k)), z1 = static_cast<int>(rz) + block_ends(line(k));
                    const Spot middle{(x0 + x1 + 1) / 2.0, site->ground + 1.0, (z0 + z1 + 1) / 2.0};
                    const double out = std::max(std::abs(middle.x - site->x), std::abs(middle.z - site->z));
                    offer(number + i * 8 + k, middle, x0, z0, x1 - x0 + 1, z1 - z0 + 1, middle.y, out < spacing ? kSquare : out < 2 * spacing ? kMiddleOfTown : kElsewhere);
                }
            }
        }
        std::erase_if(commons_, [&](const auto& entry) { return nearest_viewer(entry.second.middle.x, entry.second.middle.z) > kCommonsKept; });
    }
    // One at a time, the nearest first.
    std::pair<double, int> best{1e9, 0};
    for (const auto& [key, common] : commons_) {
        const bool under_way = common.asked > 0;
        if (under_way || time_ >= common.again) {
            const double rank = (under_way ? 0 : common.usable ? 1000 : 10) + nearest_viewer(common.middle.x, common.middle.z);
            best = std::min(best, {rank, key});
        }
    }
    if (best.first < 1e9) {
        Common& common = commons_.at(best.second);
        const int end = std::min(common.next.size(), common.asked + kCommonsAtOnce);
        for (; common.asked < end; ++common.asked) {
            ask(common.next.question(common.asked), {Purpose::Kind::common, {}, 0, 0, static_cast<std::size_t>(best.second), common.asked});
        }
    }
}

void Life::run_idlers() {
    for (std::size_t n = idlers_.size(); n-- > 0;) {
        Idler& i = idlers_[n];
        const auto common = commons_.find(i.common);
        if (lost_.contains(i.id) || common == commons_.end() || nearest_viewer(i.at.x, i.at.z) > kWalkerRing.gone) {
            orders_.remove.push_back(i.id);
            idlers_.erase(idlers_.begin() + static_cast<std::ptrdiff_t>(n));
            continue;
        }
        if (i.pause > 0) {
            i.pause -= kStepSeconds;
            continue;
        }
        const Commons& map = common->second.map;
        if (i.path.points.empty()) {
            // Somewhere not too far: people look at one stall after another.
            for (int tries = 0; tries < 6; ++tries) {
                const int goal = rng_.of(map.open());
                if (distance(map.place(goal), i.at) < 26) {
                    if (auto way = map.way(map.cell_at(i.at), goal)) {
                        i.path = std::move(*way);
                        i.along = 0;
                    }
                    break;
                }
            }
            if (i.path.points.empty()) {
                i.pause = 1;
                continue;
            }
        }
        i.along += i.pace * kStepSeconds;
        const Pose pose = i.path.at(std::min(i.along, i.path.length()));
        i.at = pose.at;
        orders_.steps.push_back({i.id, pose.at, yaw_of(pose.along_x, pose.along_z), 0});
        if (i.along >= i.path.length()) {
            i.path = {};
            i.pause = rng_.chance(0.25) ? 0.5 : rng_.range(2, 16);
        }
    }
    for (const Watcher& w : watchers_) {
        spawn_idlers(w);
    }
}

void Life::spawn_idlers(const Watcher& watcher) {
    const Spot& eye = watcher.viewer.at;
    std::map<int, int> there;
    for (const Idler& i : idlers_) {
        ++there[i.common];
    }
    const auto near = std::ranges::count_if(idlers_, [&](const Idler& i) { return distance(i.at, eye) < kWalkerRing.gone; });
    int left = std::min(6, limits_.people * limits_.in_squares / 100 - static_cast<int>(near));
    for (const auto& [key, common] : commons_) {
        if (!common.usable || common.map.open().empty()) {
            continue;
        }
        const int goal = static_cast<int>(static_cast<double>(common.map.open().size()) / common.cells_each * limits_.crowding / 100);
        for (int tries = 0; tries < 3 && left > 0 && there[key] < goal && room_for_people(watcher); ++tries) {
            const Spot at = common.map.place(rng_.of(common.map.open()));
            if (distance(at, eye) > kWalkerRing.to || !may_appear(at)) {
                continue;
            }
            const Stroller who = pick_someone(setting_at(at.x, at.z), at);
            Idler i;
            i.id = take_ids(1);
            i.common = key;
            i.pace = who.pace * 0.8;
            i.pause = rng_.range(0, 8);
            i.at = at;
            orders_.mobs.push_back({i.id, who.who.type, Mind::none, who.who.options, at, static_cast<float>(rng_.range(-180, 180))});
            idlers_.push_back(std::move(i));
            ++there[key];
            --left;
        }
    }
}

void Life::run_posts() {
    for (std::size_t i = 0; i < posts_.size(); ++i) {
        Post& post = posts_[i];
        const double away = nearest_viewer(post.at.x, post.at.z);
        if (post.id != 0) {
            if (away > kStillRing.gone || lost_.contains(post.id)) {
                orders_.remove.push_back(post.id);
                post.id = 0;
                post.again = time_ + 5;
            }
        } else if (!post.asked && away < kStillRing.to && time_ >= post.again && is_built(post.at.x, post.at.z)) {
            post.asked = true;
            ask({static_cast<int>(std::floor(post.at.x)), static_cast<int>(std::lround(post.at.y)), static_cast<int>(std::floor(post.at.z)), 1},
                {Purpose::Kind::post, {}, post.at.y, 0, i, 0});
        }
    }
}

// ---- Animals, and people who stay about ----

void Life::run_roamers() {
    for (std::size_t i = roamers_.size(); i-- > 0;) {
        Roamer& r = roamers_[i];
        if (lost_.contains(r.id) || nearest_viewer(r.at.x, r.at.z) > kRoamerRing.gone) {
            orders_.remove.push_back(r.id);
            // It may have been given a goal, or life, only a moment ago.
            std::erase_if(orders_.walks, [&](const Walk& walk) { return walk.id == r.id; });
            if (std::erase_if(orders_.mobs, [&](const SpawnMob& mob) { return mob.id == r.id; }) > 0) {
                orders_.remove.pop_back();
            }
            roamers_.erase(roamers_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if ((steps_ + static_cast<long>(r.id)) % 10 == 0) {
            orders_.where.push_back(r.id);
        }
        constexpr double kTooLong = 20;
        if (r.walking > 0) {
            r.walking += kStepSeconds;
            if (r.walking > kTooLong) {
                r.walking = 0;
                r.rest = 1;
            }
            continue;
        }
        r.rest -= kStepSeconds;
        if (r.rest <= 0 && !r.asked) {
            const double angle = rng_.range(0, 2 * std::numbers::pi), away = r.reach * std::sqrt(rng_.unit());
            const double x = r.home.x + std::cos(angle) * away, z = r.home.z + std::sin(angle) * away;
            r.asked = true;
            const double y = r.moves == Moves::walks ? r.at.y : r.home.y;
            ask({static_cast<int>(std::floor(x)), static_cast<int>(std::lround(y)), static_cast<int>(std::floor(z)), 6}, {Purpose::Kind::next_goal, {}, 0, r.id, 0, 0});
        }
    }
    for (const Watcher& w : watchers_) {
        scout(w);
    }
}

void Life::scout(const Watcher& w) {
    const Spot& eye = w.viewer.at;
    int people = 0, animals = 0;
    for (const Roamer& r : roamers_) {
        if (distance(r.at, eye) < kRoamerRing.to) {
            ++(r.people ? people : animals);
        }
    }
    if (people >= limits_.roaming_people && animals >= limits_.animals) {
        return;
    }
    const int tries = time_ - w.since < 3 * kSettlingIn ? 4 : 1;
    for (int i = 0; i < tries; ++i) {
        const double angle = rng_.range(0, 2 * std::numbers::pi), away = rng_.range(kRoamerRing.from, kRoamerRing.to);
        const double x = eye.x + std::cos(angle) * away, z = eye.z + std::sin(angle) * away;
        const double y = expected_ground(x, z);
        if (!is_built(x, z) || !may_appear({x, y, z}) || on_roadway(x, z)) {
            continue;
        }
        // Country has room for more animals, towns for more people.
        const bool country = setting_at(x, z) == Setting::country;
        if (country ? animals >= limits_.animals : people >= limits_.roaming_people || !room_for_people(w)) {
            continue;
        }
        ask({static_cast<int>(std::floor(x)), static_cast<int>(y), static_cast<int>(std::floor(z)), 8}, {Purpose::Kind::new_band, {}, 0, 0, 0, 0});
    }
}

// ---- The sea ----

void Life::run_ships() {
    shipping_.step(kStepSeconds);
    for (std::size_t i = shipping_.ships().size(); i-- > 0;) {
        const Ship& s = shipping_.ships()[i];
        if (lost_.contains(s.id) || nearest_viewer(s.x, s.z) > kShipRing.gone || !is_built(s.x, s.z)) {
            orders_.remove.push_back(s.id);
            shipping_.remove(i);
            continue;
        }
        const Body b = shipping_.body(s);
        orders_.steps.push_back({s.id, b.middle, yaw_of(b.along_x, b.along_z), 0});
    }
    for (const Watcher& w : watchers_) {
        const Spot& eye = w.viewer.at;
        const auto near = std::ranges::count_if(shipping_.ships(), [&](const Ship& s) { return std::hypot(s.x - eye.x, s.z - eye.z) < kShipRing.to; });
        if (near >= limits_.ships || static_cast<int>(shipping_.ships().size()) >= limits_.all_ships || steps_ % 5 != 0) {
            continue;
        }
        const double angle = rng_.range(0, 2 * std::numbers::pi), away = rng_.range(kShipRing.from, kShipRing.to);
        const Spot at{eye.x + std::cos(angle) * away, sea_level + 1, eye.z + std::sin(angle) * away};
        if (!is_built(at.x, at.z) || !may_appear(at)) {
            continue;
        }
        double total = 0;
        std::vector<double> weights;
        for (const VehicleKind& kind : fleet_.kinds) {
            total += kind.uses(Way::sea) ? kind.weight : 0;
            weights.push_back(total);
        }
        const auto kind = static_cast<int>(std::ranges::lower_bound(weights, rng_.unit() * total) - weights.begin());
        if (shipping_.place(at.x, at.z, kind, next_id_)) {
            take_ids(1);
            const Ship& s = shipping_.ships().back();
            const Body b = shipping_.body(s);
            orders_.models.push_back({s.id, s.look, b.middle, yaw_of(b.along_x, b.along_z), 0});
        }
    }
}

std::string Life::summary() const {
    const auto people = std::ranges::count_if(roamers_, &Roamer::people);
    std::size_t parked = 0;
    for (const CarPark& park : car_parks_) {
        parked += park.cars.size();
    }
    const int trams = trams_near({}, 1e9);
    const auto posted = std::ranges::count_if(posts_, [](const Post& p) { return p.id != 0; });
    std::string text = std::format("{} vehicles driving{}, {} parked, {} ships; {} people walking by, {} in squares, {} finding their own way, {} at their posts; {} animals", traffic_.vehicles().size(), trams > 0 ? std::format(" ({} of them trams)", trams) : std::string{}, parked,
                       shipping_.ships().size(), walkers_.size(), idlers_.size(), people, posted, roamers_.size() - static_cast<std::size_t>(people));
    for (const auto& part : parts_) {
        if (const std::string more = part->summary(); !more.empty()) {
            text += "; " + more;
        }
    }
    return text;
}
