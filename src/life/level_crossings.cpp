#include "life/level_crossings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <utility>

#include "life/network.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "life/walkways.hpp"

namespace {

constexpr double kOverTrack = 3.0;     // whoever's middle comes nearer to a track's is in the way of a train
constexpr double kSameHeight = 2.5;
constexpr double kGateBefore = 2.0;    // a gate stands so far before that
constexpr double kBetweenTracks = 14;  // tracks nearer than this along a road share their gates
constexpr double kTogether = 28;       // and pieces of ways nearer than this are one crossing
constexpr double kAhead = 18;          // seconds before the train
constexpr double kBells = 2.5, kFalls = 3, kRises = 3;
constexpr double kStaysShut = 1.5;     // after the last train
constexpr double kTooLong = 30;        // then the report tells who is in the way
constexpr double kStopBefore = 3;      // a train waits so far before a crossing
constexpr std::array kLengths{4, 7, 10, 13};
constexpr double kSeen = 105, kGone = 125;

std::string name_of(int length) { return std::format("crossing gate {}", length); }

}  // namespace

std::vector<Model> gate_models() {
    std::vector<Model> out;
    for (const int length : kLengths) {
        Model m{name_of(length), {}};
        const auto part = [&](const char* block, double from, double to, double thick) {
            const auto t = static_cast<float>(thick);
            m.parts.push_back({block, -t / 2, 1.0F - t / 2, static_cast<float>(from), t, t, static_cast<float>(to - from)});
        };
        part("white_concrete", -0.6, length, 0.12);
        part("gray_concrete", -1.0, -0.4, 0.4);
        for (double z = 0.6; z + 1 < length; z += 3) {
            part("red_concrete", z, z + 1, 0.14);
        }
        part("redstone_block", length - 0.15, length, 0.2);
        out.push_back(std::move(m));
    }
    return out;
}

bool LevelCrossings::ready(const Network& network, const Railway& railway) const { return version_ == railway.version() && lanes_ == network.lanes().size(); }

// Finds where one way lies over tracks.
void LevelCrossings::add(const Railway& railway, const Path& path, double begin, double end, bool walk, int way) {
    if (path.points.size() < 2) {
        return;
    }
    const RailNet& net = railway.net();
    std::vector<std::pair<double, double>> hits;
    for (double s = begin; s <= end;) {
        const Spot p = path.at(s).at;
        const double away = net.to_track(p, kSameHeight);
        if (away < kOverTrack) {
            if (hits.empty() || s - hits.back().second > kBetweenTracks) {
                hits.emplace_back(s, s);
            }
            hits.back().second = s;
        }
        s += std::max(0.5, away - kOverTrack);
    }
    for (const auto& [from, to] : hits) {
        const Spot middle = path.at((from + to) / 2).at;
        const double reach = (to - from) / 2 + kGateBefore + 1;
        auto site = std::ranges::find_if(sites_, [&](const Site& s) { return std::hypot(s.at.x - middle.x, s.at.z - middle.z) < kTogether && std::abs(s.at.y - middle.y) < 4; });
        if (site == sites_.end()) {
            sites_.push_back({});
            site = sites_.end() - 1;
            site->at = middle;
        }
        site->reach = std::max(site->reach, std::hypot(site->at.x - middle.x, site->at.z - middle.z) + reach);
        site->pieces.push_back({walk, way, from - kGateBefore, to + kGateBefore, -1});
    }
}

// One arm across all lanes that arrive side by side.
void LevelCrossings::put_arms(const Network& network, Site& site) const {
    struct Arriving {
        Pose pose;
    };
    std::vector<Arriving> all;
    for (const Piece& p : site.pieces) {
        if (p.walk) {
            continue;
        }
        const Lane& lane = network.lanes()[static_cast<std::size_t>(p.way)];
        if (!lane.is_turn() && p.from > lane.begin + 1) {
            all.push_back({lane.path.at(p.from)});
        }
    }
    std::vector<bool> done(all.size(), false);
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (done[i]) {
            continue;
        }
        const Pose& a = all[i].pose;
        const double rx = -a.along_z, rz = a.along_x;  // to the right
        double left = 0, right = 0, before = 0;
        for (std::size_t k = i; k < all.size(); ++k) {
            const Pose& b = all[k].pose;
            const double dx = b.at.x - a.at.x, dz = b.at.z - a.at.z, side = dx * rx + dz * rz, ahead = dx * a.along_x + dz * a.along_z;
            if (a.along_x * b.along_x + a.along_z * b.along_z > 0.9 && std::abs(side) < 12 && std::abs(ahead) < 8) {
                done[k] = true;
                left = std::min(left, side);
                right = std::max(right, side);
                before = std::min(before, ahead);
            }
        }
        constexpr double kKerb = 2.3, kBeyond = 1.4;
        const double span = right - left + kKerb + kBeyond, x = a.at.x + rx * (left - kKerb) + a.along_x * before, z = a.at.z + rz * (left - kKerb) + a.along_z * before;
        const auto length = std::ranges::find_if(kLengths, [&](int l) { return l >= span - 0.3; });
        site.arms.push_back({{x, a.at.y, z}, yaw_of(rx, rz), length == kLengths.end() ? kLengths.back() : *length, 0, 0});
    }
}

void LevelCrossings::find(const Scene& scene, const Railway& railway) {
    const auto& lanes = scene.network.lanes();
    const auto& ways = scene.walkways.all();
    if (version_ == railway.version() && lanes_ == lanes.size() && ways_ == ways.size()) {
        return;
    }
    // Afresh, as a new way may belong to a crossing that is known. What is shut now is shut again in the same step.
    sites_.clear();
    over_.clear();
    for (std::size_t i = 0; i < lanes.size(); ++i) {
        add(railway, lanes[i].path, lanes[i].begin, lanes[i].end, false, static_cast<int>(i));
    }
    for (std::size_t i = 0; i < ways.size(); ++i) {
        add(railway, ways[i].path, 0, ways[i].path.length(), true, static_cast<int>(i));
    }
    for (Site& site : sites_) {
        put_arms(scene.network, site);
    }
    lanes_ = lanes.size();
    ways_ = ways.size();
    version_ = railway.version();
}

const std::vector<LevelCrossings::Over>& LevelCrossings::on_the_way(const Train& t) {
    auto& [route, over] = over_[t.number];
    if (route != t.route) {
        route = t.route;
        over.clear();
        const Path& path = t.route->path;
        for (std::size_t i = 0; i < sites_.size(); ++i) {
            const Site& site = sites_[i];
            for (std::size_t k = 0; k < path.points.size();) {
                const Spot& p = path.points[k];
                const double away = std::hypot(p.x - site.at.x, p.z - site.at.z) - site.reach;
                if (away < 0 && std::abs(p.y - site.at.y) < 4) {
                    const double s = path.travelled[k];
                    if (over.empty() || over.back().site != i || s - over.back().to > 60) {
                        over.push_back({i, s, s});
                    }
                    over.back().to = s;
                }
                // The points lie about a block apart, at most a little more.
                k += static_cast<std::size_t>(std::max(1.0, away / 1.5));
            }
        }
    }
    return over;
}

void LevelCrossings::close(Scene& scene, Site& site) {
    for (Piece& p : site.pieces) {
        p.closure = p.walk ? scene.close_walkway(p.way, p.from, p.to) : scene.traffic.close_lane(p.way, p.from, p.to);
    }
    site.state = State::closing;
    site.since = site.held = 0;
}

void LevelCrossings::open(Scene& scene, Site& site) {
    for (Piece& p : site.pieces) {
        if (p.closure >= 0) {
            p.walk ? scene.reopen_walkway(p.closure) : scene.traffic.reopen(p.closure);
        }
        p.closure = -1;
    }
    site.state = State::open;
    site.since = site.held = 0;
}

// Whoever a train would touch, wherever they came from: also the tail of a lorry that swings out of a turn beside the track, for
// which no piece of a lane was shut. And whoever is still between the gates.
std::string LevelCrossings::who_is_in(const Scene& scene, const Railway& railway, const Site& site) const {
    const auto on_track = [&](const Body& b) {
        constexpr double kTrainHalf = 1.8, kEvery = 0.8;  // a little more than it is wide
        for (double along = -b.length / 2;; along = std::min(along + kEvery, b.length / 2)) {
            for (const double side : {-b.width / 2, 0.0, b.width / 2}) {
                const Spot p{b.middle.x + b.along_x * along - b.along_z * side, b.middle.y, b.middle.z + b.along_z * along + b.along_x * side};
                if (railway.net().to_track(p, kSameHeight) < kTrainHalf) {
                    return true;
                }
            }
            if (along >= b.length / 2) {
                return false;
            }
        }
    };
    for (const Vehicle& v : scene.traffic.vehicles()) {
        const Bodies b = scene.traffic.bodies(v);
        const auto length = b.vehicle.length + (b.trailer ? b.trailer->length : 0);
        if (std::hypot(b.vehicle.middle.x - site.at.x, b.vehicle.middle.z - site.at.z) > site.reach + length + 2 || std::abs(b.vehicle.middle.y - site.at.y) > 4) {
            continue;
        }
        if (on_track(b.vehicle) || (b.trailer && on_track(*b.trailer))) {
            return std::format("vehicle {} on the track", v.id);
        }
        for (const Piece& p : site.pieces) {
            if (p.walk || !std::ranges::contains(v.lanes, p.way)) {
                continue;
            }
            const Path& path = scene.network.lanes()[static_cast<std::size_t>(p.way)].path;
            // Not up to the gate itself: there they wait.
            for (double s = p.from + 0.8; s <= p.to; s += 1) {
                const Pose at = path.at(s);
                const Body here{at.at, at.along_x, at.along_z, 0, 1, 1};
                if (touch(b.vehicle, here) || (b.trailer && touch(*b.trailer, here))) {
                    return std::format("vehicle {}", v.id);
                }
            }
        }
    }
    for (const Piece& p : site.pieces) {
        if (p.walk && scene.someone_in(p.way, p.from, p.to)) {
            return std::format("a walker on way {}", p.way);
        }
    }
    return {};
}

void LevelCrossings::step(Scene& scene, Railway& railway) {
    if (!ready(scene.network, railway) || ways_ != scene.walkways.all().size()) {
        std::vector<Site> before = std::move(sites_);
        find(scene, railway);
        std::vector<std::pair<Spot, double>> places;
        for (const Site& site : sites_) {
            places.emplace_back(site.at, site.reach);
        }
        railway.keep_clear(std::move(places));
        for (Site& was : before) {
            for (Arm& arm : was.arms) {
                if (arm.id != 0) {
                    scene.orders.remove.push_back(arm.id);
                }
            }
            const auto same = std::ranges::find_if(sites_, [&](const Site& s) { return std::hypot(s.at.x - was.at.x, s.at.z - was.at.z) < kTogether; });
            if (same != sites_.end()) {
                same->is_new = false;
            }
            if (was.state != State::open) {
                open(scene, was);
                if (same != sites_.end() && same->state == State::open) {
                    close(scene, *same);
                    same->since = kBells + kFalls;
                    same->lift = 0;
                }
            }
        }
    }
    std::set<std::size_t> wanted;
    std::map<int, double> until;
    std::set<int> there;
    for (const Train& t : railway.trains()) {
        there.insert(t.number);
        for (const Over& o : on_the_way(t)) {
            if (railway.rear(t) > o.to + 1) {
                continue;
            }
            const double left = o.from - t.front;
            double seconds = left / std::max(t.speed, 8.0);
            if (!t.stops.empty() && t.stops.front().front < o.from) {
                seconds += std::max(0.0, t.stays - t.stood);
            }
            // Who waits for a signal before the crossing needs it only when that shows green.
            const bool comes = t.speed > 0 || t.claimed > o.from - kStopBefore;
            if (left <= 0 || (comes && seconds < kAhead)) {
                wanted.insert(o.site);
            }
            const Site& site = sites_[o.site];
            const bool free = site.state == State::shut && site.held == 0;
            if (left > 0 && !free) {
                // One that stands nearer than that already, as at a platform beside the street, stays where it is.
                const double to = t.speed < 1 ? std::max(o.from - kStopBefore, t.front) : o.from - kStopBefore;
                const auto [known, is_new] = until.try_emplace(t.number, to);
                known->second = std::min(known->second, to);
            }
        }
    }
    std::erase_if(over_, [&](const auto& known) { return !there.contains(known.first); });
    for (std::size_t i = 0; i < sites_.size(); ++i) {
        Site& site = sites_[i];
        site.since += scene.seconds;
        const bool is_new = std::exchange(site.is_new, false);
        if (wanted.contains(i)) {
            if (site.state == State::open) {
                close(scene, site);
                if (is_new) {
                    // Its street became known only now, when the train is there or nearly: the gates have been down for some time.
                    site.since = kBells + kFalls;
                    site.lift = 0;
                }
            }
            if (site.state == State::closing && site.since > kBells) {
                site.lift = std::max(0.0, site.lift - scene.seconds / kFalls);
            }
            // Also once it is shut: whoever comes in later all the same must be seen before the train is there.
            if (site.state != State::open) {
                site.by = who_is_in(scene, railway, site);
                site.held = site.by.empty() ? 0 : site.held + scene.seconds;
                if (site.state == State::closing && site.by.empty() && site.lift == 0) {
                    site.state = State::shut;
                    site.since = 0;
                }
            }
            if (site.state == State::shut) {
                site.since = 0;
            }
        } else {
            if (site.state != State::open && site.since > kStaysShut) {
                open(scene, site);
            }
            if (site.state == State::open) {
                site.lift = std::min(1.0, site.lift + scene.seconds / kRises);
            }
        }
    }
    railway.bar(std::move(until));
    show(scene);
}

void LevelCrossings::show(Scene& scene) {
    if (models_.empty()) {
        for (const int length : kLengths) {
            const auto found = std::ranges::find(scene.fleet.models, name_of(length), &Model::name);
            if (found == scene.fleet.models.end()) {
                return;
            }
            models_[length] = static_cast<std::uint16_t>(found - scene.fleet.models.begin());
        }
    }
    displays_ = 0;
    for (Site& site : sites_) {
        for (Arm& arm : site.arms) {
            if (arm.id != 0 && scene.lost(arm.id)) {
                arm.id = 0;
            }
            const double away = scene.nearest_viewer(arm.at.x, arm.at.z);
            if (arm.id != 0 && away > kGone) {
                scene.orders.remove.push_back(arm.id);
                arm.id = 0;
            }
            constexpr float kUp = -82;
            const auto pitch = static_cast<float>(kUp * site.lift);
            if (arm.id == 0 && away < kSeen && scene.is_built(arm.at.x, arm.at.z)) {
                arm.id = scene.take_ids(1);
                scene.orders.models.push_back({arm.id, models_.at(arm.length), arm.at, arm.yaw, pitch});
                arm.shown = site.lift;
            } else if (arm.id != 0 && arm.shown != site.lift) {
                scene.orders.steps.push_back({arm.id, arm.at, arm.yaw, pitch});
                arm.shown = site.lift;
            }
            displays_ += arm.id != 0 ? static_cast<int>(scene.fleet.models[models_.at(arm.length)].parts.size()) : 0;
        }
    }
}

std::string LevelCrossings::summary() const {
    if (sites_.empty()) {
        return {};
    }
    const auto shut = std::ranges::count_if(sites_, [](const Site& s) { return s.state != State::open; });
    std::string out = std::format("{} level crossings, {} shut", sites_.size(), shut);
    for (const Site& s : sites_) {
        if (s.held > kTooLong) {
            out += std::format("; the one at {:.0f},{:.0f} waits for {} since {:.0f} s", s.at.x, s.at.z, s.by, s.held);
        }
    }
    return out;
}
