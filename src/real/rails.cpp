#include "real/rails.hpp"

#include "real/lanes.hpp"
#include "real/streets.hpp"

#include <array>
#include <set>

namespace real {

namespace {

constexpr int kTramWire = 7, kTrainWire = 7;  // blocks above the rails

// Every column that a straight line passes, one step at a time, never across a corner.
template <typename Action>
void along_line(Metres from, Metres to, Action action) {
    int x = column(from.x), z = column(from.z);
    const int x1 = column(to.x), z1 = column(to.z), sx = x1 > x ? 1 : -1, sz = z1 > z ? 1 : -1;
    const int nx = std::abs(x1 - x), nz = std::abs(z1 - z);
    int ix = 0, iz = 0;
    action(x, z);
    while (ix < nx || iz < nz) {
        const bool step_x = (1 + 2 * ix) * nz < (1 + 2 * iz) * nx;
        (step_x ? x : z) += step_x ? sx : sz;
        ++(step_x ? ix : iz);
        action(x, z);
    }
}

class Tracks {
public:
    Tracks(World& world, const Ground& g)
        : world_(world), g_(g), s_(*g.survey), upright_(world.id("iron_chain[axis=y,waterlogged=false]")) {}

    int rail_y(const Course& c, float at) const {
        const Sample p = c.at(at);
        const float level = c.storey == 0 ? s_.land.near(column(p.at.x), column(p.at.z)) : p.base;
        return kSea + Ground::floor_half(half_blocks(level + p.raise));
    }
    void wires(const Course& c);
    void poles(const Course& c);
    void stop(const Spot& spot);
    void crossing(const Course& road, const Course& rail, const Sample& at);
    void draw_wires();

private:
    void set(int x, int y, int z, std::string_view block) { world_.set(x, y, z, world_.id(block)); }
    // Remembers one step of a wire; draw_wires places them all together, when it is known what each one joins.
    void hang(int x, int y, int z) { wires_.insert({x, y, z}); }

    World& world_;
    const Ground& g_;
    const Survey& s_;
    BlockId upright_;
    std::set<std::array<int, 3>> wires_;
};

void Tracks::wires(const Course& c) {
    // Short curves join one line to another at junctions; their wires would only darken the sky.
    constexpr float kCurve = 70;
    const Metres in = c.ahead(0), out = c.ahead(c.length());
    if (c.length() < kCurve && in.x * out.x + in.z * out.z < 0.9) {
        return;
    }
    const int high = c.way->kind == WayKind::tram ? kTramWire : kTrainWire;
    for (std::size_t i = 0; i + 1 < c.samples.size(); ++i) {
        const Metres a = c.samples[i].at, b = c.samples[i + 1].at;
        const int y = rail_y(c, c.samples[i].s) + high;
        along_line(a, b, [&](int x, int z) { hang(x, y, z); });
        // Where the wire climbs, a link joins the two heights.
        const int next = i + 2 < c.samples.size() ? rail_y(c, c.samples[i + 1].s) + high : y;
        for (int py = std::min(y, next) + 1; py < std::max(y, next); ++py) {
            world_.set_if_air(column(b.x), py, column(b.z), upright_);
        }
    }
}

// Tripwire is the one block as thin as a contact wire, and it joins at corners, so that a slanted wire reads as one line.
// Its arms are worked out from the wires' own courses, which reach past the region's edge.
void Tracks::draw_wires() {
    std::erase_if(wires_, [&](const std::array<int, 3>& at) {
        // Where a bridge passes between the track and its wire, the wire is fixed under the deck.
        for (int down = 1; down <= 4; ++down) {
            if (world_.get(at[0], at[1] - down, at[2]) != air) {
                return true;
            }
        }
        return world_.inside(at[0], at[1], at[2]) && world_.get(at[0], at[1], at[2]) != air;
    });
    for (const auto& [x, y, z] : wires_) {
        std::string state = "tripwire[attached=false,disarmed=false";
        for (const Dir d : {Dir::east, Dir::north, Dir::south, Dir::west}) {
            state += (d == Dir::south ? ",powered=false," : ",") + std::string(name_of(d)) + (wires_.contains({x + dx(d), y, z + dz(d)}) ? "=true" : "=false");
        }
        world_.set(x, y, z, world_.id(state + "]"));
    }
}

// A post at the side carries the wire. Of two tracks each has its posts on its own left, away from the other.
void Tracks::poles(const Course& c) {
    const bool tram = c.way->kind == WayKind::tram;
    const float every = tram ? 40 : 50;
    const int high = tram ? kTramWire : kTrainWire;
    for (float at = every / 2; at < c.length(); at += every) {
        const Metres p = c.at(at).at, ahead = c.ahead(at);
        const int y = rail_y(c, at);
        const bool junction = std::ranges::any_of(s_.junctions, [&](const Junction& j) { return distance(j.at, p) < 20; });
        for (float out = tram ? 2.f : 2.6f; out < 12 && !junction; out += 0.5f) {
            const Metres post{p.x + ahead.z * out, p.z - ahead.x * out};
            const int x = column(post.x), z = column(post.z);
            if (!g_.cover.has(x, z)) {
                break;
            }
            int foot = 0;
            if (c.storey == 0) {
                const Near* other = s_.storeys.at(0).find(c.way->kind == WayKind::tram ? Sort::tram : Sort::train, x, z);
                if (g_.cover.at(x, z) == Cover::building) {
                    break;
                }
                if ((other != nullptr && std::abs(other->side) < 2) || !stand_on(world_, g_, x, z, foot)) {
                    continue;
                }
            } else if (const Near* road = s_.storeys.at(c.storey).find(Sort::road, x, z); out < c.half_at(at) + 1 || (road != nullptr && road->out <= 0.5f)) {
                continue;
            } else {
                foot = y + 2;
            }
            for (int py = foot; py <= y + high + 1; ++py) {
                set(x, py, z, py == foot ? "polished_blackstone_wall" : "iron_bars");
            }
            along_line(post, p, [&](int wx, int wz) {
                if (wx != x || wz != z) {
                    hang(wx, y + high, wz);
                }
            });
            break;
        }
    }
}

// A tram stop: a level platform where it has room of its own, otherwise a shelter and a sign on the footpath.
void Tracks::stop(const Spot& spot) {
    const Course* on = nullptr;
    float at = 0;
    double best = 9;
    for (const Course& c : s_.courses) {
        if (c.way->kind != WayKind::tram || c.storey != 0) {
            continue;
        }
        for (const Sample& p : c.samples) {
            if (const double d = distance(p.at, spot.at); d < best) {
                best = d;
                on = &c;
                at = p.s;
            }
        }
    }
    if (on == nullptr) {
        return;
    }
    const Storey& ground = s_.storeys.at(0);
    constexpr float kHalf = 15, kEdge = 1.8f, kBack = 4.8f;
    const Metres middle = on->at(at).at;
    // Which columns lie beside the track on its left: that is where the doors open.
    struct Cell {
        int x, z;
        float along, side;
    };
    std::vector<Cell> cells;
    bool level = true;
    for (int z = column(middle.z) - 18; z <= column(middle.z) + 18; ++z) {
        for (int x = column(middle.x) - 18; x <= column(middle.x) + 18; ++x) {
            const Metres ahead = on->ahead(at);
            const double px = x + 0.5 - middle.x, pz = z + 0.5 - middle.z;
            const float along = static_cast<float>(px * ahead.x + pz * ahead.z), side = static_cast<float>(pz * ahead.x - px * ahead.z);
            if (!g_.cover.has(x, z) || std::abs(along) > kHalf || side > -kEdge || side < -kBack) {
                continue;
            }
            cells.push_back({x, z, along, side});
            const Near* track = ground.find(Sort::tram, x, z);
            const Cover cover = g_.cover.at(x, z);
            // On a carriageway people wait at the kerb.
            level = level && cover != Cover::road && cover != Cover::building && cover != Cover::lane && !(track != nullptr && std::abs(track->side) < 1.5f);
        }
    }
    const std::string title = "Tram stop " + spot.name;
    const auto sign = [&](int x, int y, int z) {
        set(x, y, z, "iron_bars");
        set(x, y + 1, z, "iron_bars");
        set(x, y + 2, z, "white_concrete");
        set(x, y + 3, z, "lime_concrete");
        set(x, y + 4, z, "yellow_concrete_slab[type=bottom,waterlogged=false]");
        const Dir faces = std::abs(on->ahead(at).x) > std::abs(on->ahead(at).z) ? Dir::east : Dir::south;
        for (const Dir d : {faces, opposite(faces)}) {
            if (world_.get(x + dx(d), y + 2, z + dz(d)) == air) {
                set(x + dx(d), y + 2, z + dz(d), "birch_wall_sign[facing=" + std::string(name_of(d)) + ",waterlogged=false]");
                SignSide side;
                std::size_t line = 0;
                std::string_view rest = title;
                while (!rest.empty() && line < side.lines.size()) {
                    std::size_t end = std::min<std::size_t>(rest.size(), 15);
                    if (end < rest.size() && rest.rfind(' ', end) != rest.npos) {
                        end = rest.rfind(' ', end);
                    }
                    side.lines[line++] = rest.substr(0, end);
                    rest.remove_prefix(std::min(rest.size(), end + (end < rest.size() && rest[end] == ' ' ? 1 : 0)));
                }
                world_.write_on(x + dx(d), y + 2, z + dz(d), SignText{side, {}});
            }
        }
    };
    if (level) {
        const int y = rail_y(*on, at) + 1;
        const auto near_back = [&](const Cell& c) { return c.side < -kBack + 1.1f; };
        for (const Cell& c : cells) {
            for (int py = kSea + Ground::floor_half(g_.top.at(c.x, c.z)); py < y; ++py) {
                set(c.x, py, c.z, "smooth_stone");
            }
            set(c.x, y, c.z, c.side > -kEdge - 1 ? "yellow_concrete_slab[type=bottom,waterlogged=false]" : "smooth_stone_slab[type=bottom,waterlogged=false]");
            if (near_back(c) && std::abs(c.along) < 5) {
                set(c.x, y, c.z, "smooth_stone");
                set(c.x, y + 1, c.z, "light_gray_stained_glass");
                set(c.x, y + 2, c.z, "light_gray_stained_glass");
            }
            if (std::abs(c.along) < 5.5f && c.side < -kEdge - 1) {
                set(c.x, y + 3, c.z, "light_gray_concrete_slab[type=top,waterlogged=false]");
            }
        }
        for (const Cell& c : cells) {
            if (near_back(c) && c.along >= 8 && c.along < 9) {
                set(c.x, y, c.z, "smooth_stone");
                sign(c.x, y + 1, c.z);
                break;
            }
        }
        return;
    }
    // Across the lane, on the footpath to the left.
    const Metres ahead = on->ahead(at);
    for (float out = 2; out < 14; out += 0.5f) {
        const int x = column(middle.x + ahead.z * out), z = column(middle.z - ahead.x * out);
        int y = 0;
        if (g_.cover.has(x, z) && (g_.cover.at(x, z) == Cover::footpath || g_.cover.at(x, z) == Cover::kerb) && stand_on(world_, g_, x, z, y)) {
            sign(x, y, z);
            break;
        }
    }
}

// Saltires and gates where trains cross a road.
void Tracks::crossing(const Course& road, const Course& rail, const Sample& at) {
    for (const float way : {-1.f, 1.f}) {
        const float s = std::clamp(at.s + way * 5, 0.f, road.length());
        const Metres p = road.at(s).at, ahead = road.ahead(s);
        const float side = way * (road.half_at(s) + 1.5f);  // on the left of those who arrive
        const int x = column(p.x - ahead.z * side), z = column(p.z + ahead.x * side);
        int y = 0;
        const Near* track = s_.storeys.at(0).find(Sort::train, x, z);
        if ((track != nullptr && std::abs(track->side) < rail.half) || !stand_on(world_, g_, x, z, y)) {
            continue;
        }
        set(x, y, z, "polished_blackstone_wall");
        set(x, y + 1, z, "iron_bars");
        set(x, y + 2, z, "red_concrete");
        set(x, y + 3, z, "white_concrete");
        set(x, y + 4, z, "red_concrete_slab[type=bottom,waterlogged=false]");
    }
}

}  // namespace

void dress_rails(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    Tracks tracks(world, g);
    std::map<std::int64_t, const Course*> rail_at;
    for (const Course& c : s.courses) {
        if (c.way->kind == WayKind::train && c.storey == 0) {
            for (const Sample& p : c.samples) {
                if (p.node != 0) {
                    rail_at[p.node] = &c;
                }
            }
        }
    }
    for (const Course& c : s.courses) {
        if ((c.way->kind == WayKind::tram || c.way->kind == WayKind::train) && c.storey >= 0) {
            tracks.poles(c);
        }
        if (sort_of(*c.way) == Sort::road && c.storey == 0) {
            for (const Sample& p : c.samples) {
                if (const auto rail = rail_at.find(p.node); p.node != 0 && rail != rail_at.end()) {
                    tracks.crossing(c, *rail->second, p);
                }
            }
        }
    }
    for (const Course& c : s.courses) {
        if ((c.way->kind == WayKind::tram || c.way->kind == WayKind::train) && c.storey >= 0) {
            tracks.wires(c);
        }
    }
    tracks.draw_wires();
    for (const Spot& spot : s.tile->spots) {
        if (spot.kind == SpotKind::tram_stop) {
            tracks.stop(spot);
        }
    }
}

}  // namespace real
