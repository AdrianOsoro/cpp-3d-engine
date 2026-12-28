#include "life/night.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <optional>

#include "core/noise.hpp"
#include "life/census.hpp"

namespace sense {

const std::vector<std::string> kUnlit{"light_gray_concrete", "air", "white_terracotta"};

namespace {

constexpr int kRoom = 10;             // blocks: lamps within one square of this size, on one floor, go together
constexpr int kToWindow = 9;          // a lamp further from any glass does not show outside
constexpr int kWindowAbove = 4, kWindowBelow = 6;
constexpr int kGroundFloor = 6;       // above the lowest lamp of the chunk
constexpr int kLampRounds = 12;       // steps in which all lamps are looked at once

int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

}  // namespace

bool is_lit(Room use, std::uint64_t room, double hour) {
    constexpr double kDayBegins = 7.5, kDayEnds = 16;
    if (hour >= kDayBegins && hour < kDayEnds) {
        return true;  // nobody sees it, so it stays as it was built
    }
    const double t = hour < 12 ? hour + 24 : hour;  // one long evening, from 16 to 31.5
    const auto roll = [&](int n) { return unit_at(room, n, 0, 0); };
    switch (use) {
        case Room::home: {
            if (roll(0) < 0.05) {
                return true;  // someone never sleeps
            }
            if (t < 16 + roll(5)) {
                return true;  // they go out one by one while the sun still shines, so that they can come on at dusk
            }
            const bool away = roll(1) < 0.14;
            const bool evening = t >= 17 + 2.3 * roll(2) && t < 21.3 + 3.7 * roll(3);
            return (evening && !away) || t >= 29.2 + 2.3 * roll(4);
        }
        case Room::work: {
            const double late = roll(3);
            return roll(0) < 0.07 || t < 17.2 + 5 * late * late || t >= 30.2 + 1.3 * roll(4);
        }
        case Room::shop: return roll(0) < 0.3 || t < 20 + 2.5 * roll(3) || t >= 30 + 1.5 * roll(4);
    }
    return true;
}

std::vector<WindowLamp> lamps_behind_windows(const Census& census, sense::ChunkKey chunk, std::uint64_t seed) {
    std::vector<WindowLamp> out;
    const auto own = census.find(chunk);
    if (own == census.end() || !own->second.loaded) {
        return out;
    }
    std::vector<const std::vector<sense::Cell>*> panes;
    bool beds = false;
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dz = -1; dz <= 1; ++dz) {
            const auto near = census.find({chunk.first + dx, chunk.second + dz});
            if (near != census.end() && near->second.loaded) {
                panes.push_back(&near->second.kinds[census::glass].cells);
                beds = beds || near->second.kinds[census::beds].total > 0;
            }
        }
    }
    int lowest = 1 << 20;
    for (const census::Kind kind : {census::sea_lamps, census::lanterns, census::warm_lamps}) {
        for (const sense::Cell& at : own->second.kinds[kind].cells) {
            lowest = std::min(lowest, at.y);
        }
    }
    std::uint8_t look = 0;
    for (const census::Kind kind : {census::sea_lamps, census::lanterns, census::warm_lamps}) {
        for (const sense::Cell& at : own->second.kinds[kind].cells) {
            const bool shows = std::ranges::any_of(panes, [&](const std::vector<sense::Cell>* cells) {
                return std::ranges::any_of(*cells, [&](const sense::Cell& p) {
                    return p.y <= at.y + kWindowAbove && p.y >= at.y - kWindowBelow && std::abs(p.x - at.x) <= kToWindow && std::abs(p.z - at.z) <= kToWindow;
                });
            });
            if (shows) {
                const Room use = at.y - lowest <= kGroundFloor && !beds ? Room::shop : beds ? Room::home : Room::work;
                out.push_back({at, use, hash_at(seed, floor_div(at.x, kRoom), at.y, floor_div(at.z, kRoom)), look});
            }
        }
        ++look;
    }
    return out;
}

void Windows::step(const std::string& player, const sense::Place& eye, double hour, long step, const std::map<sense::ChunkKey, std::vector<WindowLamp>>& lamps, std::vector<sense::Look>& out) {
    std::vector<sense::Look> changes;
    for (const std::string& name : kUnlit) {
        changes.push_back({player, name, {}});
    }
    sense::Look real{player, "", {}};
    std::size_t changed = 0;
    const auto distance_to = [&](const sense::Cell& at) { return std::hypot(at.x + 0.5 - eye.x, at.z + 0.5 - eye.z); };
    // First what is out of reach: the player's game may forget it, so we have to as well.
    for (auto it = off_.begin(); it != off_.end() && changed < kAtOnce;) {
        if (distance_to(it->first) > kForget) {
            real.cells.push_back(it->first);
            it = off_.erase(it);
            ++changed;
        } else {
            ++it;
        }
    }
    for (const auto& [chunk, list] : lamps) {
        if ((chunk.first * 5 + chunk.second * 7 + step) % kLampRounds != 0) {
            continue;
        }
        for (const WindowLamp& lamp : list) {
            const double away = distance_to(lamp.at);
            const auto off = off_.find(lamp.at);
            if ((away > kReach && off == off_.end()) || changed >= kAtOnce) {
                continue;
            }
            const bool someone = away < kAwake && std::abs(lamp.at.y - eye.y) < 6;
            const bool lit = someone || is_lit(lamp.use, lamp.room, hour);
            if (lit && off != off_.end()) {
                real.cells.push_back(lamp.at);
                off_.erase(off);
                ++changed;
            } else if (!lit && off == off_.end()) {
                changes[lamp.look].cells.push_back(lamp.at);
                off_.emplace(lamp.at, lamp.look);
                ++changed;
            }
        }
    }
    changes.push_back(std::move(real));
    for (sense::Look& change : changes) {
        if (!change.cells.empty()) {
            out.push_back(std::move(change));
        }
    }
}

}  // namespace sense
