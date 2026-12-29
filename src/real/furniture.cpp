// What stands beside the streets: lights, signs, names, lamps, benches and statues.
#include <numbers>
#include <set>

#include "real/streets.hpp"

namespace real {

namespace {

// Minecraft counts sixteenths of a turn clockwise from south; the sign is read from where `reader` points.
std::string turned_to(Metres reader) {
    const double turns = std::atan2(-reader.x, reader.z) / (2 * std::numbers::pi);
    return "[rotation=" + std::to_string((static_cast<int>(std::lround(turns * 16)) % 16 + 16) % 16) + ",waterlogged=false]";
}

SignSide words_on(std::string_view text, Dye ink, bool glowing) {
    constexpr std::size_t kWide = 15, kLines = 4;
    std::vector<std::string> lines;
    while (!text.empty()) {
        const std::string_view word = text.substr(0, text.find(' '));
        text.remove_prefix(std::min(text.size(), word.size() + 1));
        if (!lines.empty() && lines.back().size() + 1 + word.size() <= kWide) {
            lines.back() += " " + std::string(word);
        } else {
            lines.emplace_back(word.substr(0, kMostLineBytes / 2));
        }
    }
    SignSide side;
    side.ink = ink;
    side.glowing = glowing;
    const std::size_t count = std::min(lines.size(), kLines), first = (kLines - count) / 2;
    for (std::size_t i = 0; i < count; ++i) {
        side.lines[first + i] = lines[i];
    }
    return side;
}

class Furniture {
public:
    Furniture(World& world, const Ground& g) : world_(world), g_(g), s_(*g.survey), taken_(s_.x0, s_.z0, kPad, 0) {}

    void set(int x, int y, int z, std::string_view block) { world_.set(x, y, z, world_.id(block)); }

    // The nearest free place on a footpath, or on grass where there is none; reserved for the caller.
    bool place_near(Metres at, int reach, int& x, int& y, int& z) {
        double nearest = reach + 0.01;
        bool found = false;
        for (int pz = column(at.z) - reach; pz <= column(at.z) + reach; ++pz) {
            for (int px = column(at.x) - reach; px <= column(at.x) + reach; ++px) {
                if (!g_.cover.has(px, pz) || taken_.at(px, pz) != 0) {
                    continue;
                }
                const Cover cover = g_.cover.at(px, pz);
                const bool grass = cover == Cover::strip || cover == Cover::green || cover == Cover::island;
                if ((!grass && cover != Cover::footpath && cover != Cover::kerb) || brushes_cars(s_, px, pz)) {
                    continue;
                }
                const double d = distance({px + 0.5, pz + 0.5}, at) + (grass ? 0.8 : cover == Cover::kerb ? 1.2 : 0) + ((g_.top.at(px, pz) & 1) != 0 ? 0.9 : 0);  // on a slab it would need a bump
                if (d < nearest) {
                    nearest = d;
                    x = px;
                    z = pz;
                    found = true;
                }
            }
        }
        if (found) {
            taken_.at(x, z) = 1;
            stand_on(world_, g_, x, z, y);
        }
        return found;
    }
    void sign(int x, int y, int z, std::string_view wood, Metres reader, const SignText& text) {
        set(x, y, z, std::string(wood) + "_sign" + turned_to(reader));
        world_.write_on(x, y, z, text);
    }
    bool name_plate(Metres at, Metres reader, std::string_view name, int reach = 6) {
        int x = 0, y = 0, z = 0;
        const bool found = place_near(at, reach, x, y, z);
        if (found) {
            set(x, y, z, "iron_bars");
            set(x, y + 1, z, "iron_bars");
            const SignSide side = words_on(name, Dye::white, true);
            sign(x, y + 2, z, "warped", reader, {side, side});
        }
        return found;
    }
    void lights(Metres at, bool go) {
        int x = 0, y = 0, z = 0;
        if (place_near(at, 4, x, y, z)) {
            set(x, y, z, "polished_blackstone_wall");
            set(x, y + 1, z, "iron_bars");
            set(x, y + 2, z, "iron_bars");
            // Walls are half a block wide, about the size of a real signal with its backing board.
            set(x, y + 3, z, go ? "prismarine_wall" : "polished_blackstone_wall");
            set(x, y + 4, z, go ? "polished_blackstone_wall" : "red_nether_brick_wall");
        }
    }
    void order(Metres at, Metres reader, bool stop) {
        int x = 0, y = 0, z = 0;
        if (place_near(at, 4, x, y, z)) {
            set(x, y, z, "andesite_wall");
            set(x, y + 1, z, "andesite_wall");
            sign(x, y + 2, z, stop ? "crimson" : "birch", reader, {words_on(stop ? "STOP" : "GIVE WAY", stop ? Dye::white : Dye::red, stop), {}});
        }
    }
    void guide_post(Metres at) {
        int x = 0, y = 0, z = 0;
        if (place_near(at, 2, x, y, z)) {
            set(x, y, z, "diorite_wall");
        }
    }
    void lamp(Metres at) {
        int x = 0, y = 0, z = 0;
        if (place_near(at, 3, x, y, z)) {
            set(x, y, z, "polished_blackstone_wall");
            for (int h = 1; h <= 4; ++h) {
                set(x, y + h, z, "iron_bars");
            }
            set(x, y + 5, z, "sea_lantern");
            set(x, y + 6, z, "polished_blackstone_slab[type=bottom,waterlogged=false]");
        }
    }
    const Near* road_at(int x, int z) const { return s_.storeys.at(0).find(Sort::road, x, z); }
    const Course& course(const Near& near) const { return s_.courses[static_cast<std::size_t>(near.course)]; }

    void junction(const std::vector<const Junction*>& joined);
    void name_corners();
    void thing(const Spot& spot);

private:
    static Metres beside(const Course& c, float at, float side) {
        const Metres p = c.at(at).at, ahead = c.ahead(at);
        return {p.x - ahead.z * side, p.z + ahead.x * side};
    }

    World& world_;
    const Ground& g_;
    const Survey& s_;
    Field<std::uint8_t> taken_;
};

void Furniture::junction(const std::vector<const Junction*>& joined) {
    for (const Junction* j : joined) {
        for (const Arm& arm : j->arms) {
            const Course& c = s_.courses[static_cast<std::size_t>(arm.course)];
            if (c.storey != 0) {
                continue;
            }
            for (const Mouth& m : c.mouths) {
                if (m.node != j->node || m.outward != arm.outward || m.stop < 0) {
                    continue;
                }
                // On the driver's left, and with lights also on the right.
                const float out = static_cast<float>(m.outward), left = out * (c.half_at(m.stop) + 2);
                const Metres ahead = c.ahead(m.stop);
                if (m.hold == Hold::lights) {
                    const bool go = std::abs(ahead.x) > std::abs(ahead.z);
                    lights(beside(c, m.stop, left), go);
                    lights(beside(c, m.stop, -left), go);
                } else {
                    order(beside(c, m.stop, left), {ahead.x * m.outward, ahead.z * m.outward}, m.hold == Hold::stop);
                }
            }
        }
    }
}

// Every corner where named streets meet carries the name of each: at both sides of each arm, as one passes it.
void Furniture::name_corners() {
    struct End {
        const Course* course;
        float s, mouth;
        int outward;
    };
    const auto named = [](const Course& c) {
        const WayKind kind = c.way->kind;
        return c.storey == 0 && !c.way->name.empty() && !is_motorway(*c.way) && (sort_of(*c.way) == Sort::road || kind == WayKind::service || kind == WayKind::laneway || kind == WayKind::pedestrian);
    };
    std::map<std::int64_t, std::vector<End>> corners;
    std::map<std::int64_t, float> widest;
    for (const Course& c : s_.courses) {
        for (const Sample& p : c.samples) {
            if (p.node == 0 || !named(c)) {
                continue;
            }
            float& wide = widest[p.node];
            wide = std::max(wide, c.half_at(p.s));
            for (const int outward : {-1, 1}) {
                if ((outward > 0 ? c.length() - p.s : p.s) > 0.5f) {
                    corners[p.node].push_back({&c, p.s, 0, outward});
                }
            }
        }
    }
    std::map<std::int64_t, std::int64_t> cluster;  // the junctions of divided roads are one corner
    for (const Junction& j : s_.junctions) {
        cluster[j.node] = s_.junctions[static_cast<std::size_t>(j.cluster)].node;
        for (const Arm& arm : j.arms) {
            for (End& end : corners[j.node]) {
                if (end.course == &s_.courses[static_cast<std::size_t>(arm.course)] && end.outward == arm.outward && end.s == arm.s) {
                    end.mouth = arm.inner ? -1 : arm.mouth;  // an arm between two halves of one junction has no corner
                }
            }
        }
    }
    std::map<std::int64_t, std::vector<End>> meetings;
    for (auto& [node, ends] : corners) {
        const auto of = cluster.find(node);
        for (End& end : ends) {
            end.mouth = end.mouth == 0 ? widest[node] : end.mouth;
            meetings[of == cluster.end() ? node : of->second].push_back(end);
        }
    }
    constexpr double kApart = 11;  // one plate serves both sides of a narrow lane
    std::map<std::string, std::vector<Metres>> plates;
    for (const auto& [node, ends] : meetings) {
        if (std::ranges::all_of(ends, [&](const End& end) { return end.course->way->name == ends.front().course->way->name; })) {
            continue;
        }
        for (const End& end : ends) {
            if (end.mouth < 0) {
                continue;
            }
            const Course& c = *end.course;
            const float at = std::clamp(end.s + static_cast<float>(end.outward) * (end.mouth + 1), 0.f, c.length());
            const Metres ahead = c.ahead(at);
            for (const float way : {1.f, -1.f}) {
                const Metres post = beside(c, at, way * (c.half_at(at) + 3));
                std::vector<Metres>& same = plates[c.way->name];
                // The other carriageway of a divided road lies there, not a corner.
                const bool median = std::ranges::any_of(ends, [&](const End& other) {
                    const Metres p = other.course->at(std::clamp(other.s + static_cast<float>(other.outward) * (other.mouth + 1), 0.f, other.course->length())).at;
                    const Metres here = c.at(at).at;
                    const double side = way * ((p.z - here.z) * ahead.x - (p.x - here.x) * ahead.z), along = std::abs((p.x - here.x) * ahead.x + (p.z - here.z) * ahead.z);
                    return other.course != &c && other.course->way->name == c.way->name && side > c.half_at(at) && along < side;
                });
                if (median || std::ranges::any_of(same, [&](Metres m) { return distance(m, post) < kApart; })) {
                    continue;
                }
                // The plate lies along its street, so it is read from the side.
                if (name_plate(post, {-ahead.z * way, ahead.x * way}, c.way->name)) {
                    same.push_back(post);
                }
            }
        }
        // A slip road leaves the wider one so slowly that its own corner is far away: then the plate stands on the nearest pavement.
        for (const End& end : ends) {
            constexpr float kAlong = 6;
            constexpr double kSeen = 25;
            constexpr int kFar = 16;
            const Course& c = *end.course;
            const float at = std::clamp(end.s + static_cast<float>(end.outward) * kAlong, 0.f, c.length());
            const Metres here = c.at(at).at, node_at = c.at(end.s).at, ahead = c.ahead(at);
            std::vector<Metres>& same = plates[c.way->name];
            if (std::ranges::none_of(same, [&](Metres m) { return distance(m, node_at) < kSeen; }) && name_plate(here, {-ahead.z, ahead.x}, c.way->name, kFar)) {
                same.push_back(here);
            }
        }
    }
}

void Furniture::thing(const Spot& spot) {
    static const std::set<SpotKind> known{SpotKind::bench, SpotKind::bin, SpotKind::bollard, SpotKind::letterbox, SpotKind::bicycle_stand, SpotKind::drinking_fountain,
                                          SpotKind::hook_turn, SpotKind::bus_stop};
    int x = column(spot.at.x), z = column(spot.at.z), y = 0;
    constexpr int kRoom = 4;
    if (!known.contains(spot.kind) || !g_.cover.has(x - kRoom, z - kRoom) || !g_.cover.has(x + kRoom, z + kRoom)) {
        return;
    }
    // Bins and benches keep off the kerb where there is pavement behind it: cars are wider than narrow lanes.
    const bool bulky = spot.kind == SpotKind::bin || spot.kind == SpotKind::bench || spot.kind == SpotKind::letterbox;
    const bool slim = spot.kind == SpotKind::bollard || spot.kind == SpotKind::bicycle_stand;
    if ((bulky && g_.cover.at(x, z) == Cover::kerb && place_near(spot.at, 2, x, y, z)) || (slim && (g_.top.at(x, z) & 1) != 0 && place_near(spot.at, 2, x, y, z))) {
        // It moved to a better block near by.
    } else if (taken_.at(x, z) != 0 || brushes_cars(s_, x, z) || !stand_on(world_, g_, x, z, y)) {
        if (!place_near(spot.at, 3, x, y, z)) {
            return;
        }
    }
    taken_.at(x, z) = 1;
    const Near* road = road_at(x, z);
    switch (spot.kind) {
        case SpotKind::bench: {
            Dir back = Dir::north;  // away from the nearest road
            if (road != nullptr) {
                const Metres to = course(*road).at(road->s).at;
                const double ox = spot.at.x - to.x, oz = spot.at.z - to.z;
                back = std::abs(ox) > std::abs(oz) ? (ox > 0 ? Dir::east : Dir::west) : (oz > 0 ? Dir::south : Dir::north);
            }
            set(x, y, z, "dark_oak_stairs[facing=" + std::string(name_of(back)) + ",half=bottom,shape=straight,waterlogged=false]");
            break;
        }
        case SpotKind::bin:
            set(x, y, z, "green_concrete");
            set(x, y + 1, z, "dark_oak_slab[type=bottom,waterlogged=false]");
            break;
        case SpotKind::bollard: set(x, y, z, "iron_chain[axis=y,waterlogged=false]"); break;  // as slim as the real ones
        case SpotKind::letterbox:
            set(x, y, z, "red_concrete");
            set(x, y + 1, z, "red_concrete_slab[type=bottom,waterlogged=false]");
            break;
        case SpotKind::bicycle_stand: set(x, y, z, "iron_bars"); break;
        case SpotKind::drinking_fountain:
            set(x, y, z, "andesite_wall");
            set(x, y + 1, z, "smooth_stone_slab[type=bottom,waterlogged=false]");
            break;
        case SpotKind::hook_turn:
        case SpotKind::bus_stop: {
            set(x, y, z, "andesite_wall");
            set(x, y + 1, z, "andesite_wall");
            const bool bus = spot.kind == SpotKind::bus_stop;
            const SignSide side = words_on(bus ? "Bus stop " + spot.name : "RIGHT TURN FROM LEFT ONLY", bus ? Dye::white : Dye::black, false);
            sign(x, y + 2, z, bus ? "acacia" : "birch", road == nullptr ? Metres{0, 1} : course(*road).ahead(road->s), {side, side});
            break;
        }
        default: break;
    }
}

}  // namespace

bool brushes_cars(const Survey& s, int x, int z) {
    constexpr float kTram = 2;  // from the middle of a track to the far side of the column beside a tram
    if (const Near* tram = s.storeys.at(0).find(Sort::tram, x, z); tram != nullptr && std::abs(tram->side) < kTram && tram->out < kTram) {
        return true;
    }
    constexpr float kReach = 2.4f;  // from the middle of a lane to the far side of the column beside a car
    const Near* road = s.storeys.at(0).find(Sort::road, x, z);
    if (road != nullptr && road->out > 0 && road->out + s.courses[static_cast<std::size_t>(road->course)].half_at(road->s) < kReach) {
        return true;
    }
    // Just inside a tunnel's mouth the lanes still lie open, though they are no longer on the ground.
    constexpr float kMouth = 8;
    return std::ranges::any_of(s.storeys, [&](const auto& entry) {
        const Near* under = entry.first < 0 ? entry.second.find(Sort::road, x, z) : nullptr;
        if (under == nullptr || under->out > 1) {
            return false;
        }
        const Course& c = s.courses[static_cast<std::size_t>(under->course)];
        return (c.flat_start && under->s < kMouth) || (c.flat_end && c.length() - under->s < kMouth);
    });
}

bool stand_on(World& world, const Ground& g, int x, int z, int& y) {
    if (!g.top.has(x, z)) {
        return false;
    }
    switch (g.cover.at(x, z)) {
        case Cover::water:
        case Cover::building:
        case Cover::road:
        case Cover::lane:
        case Cover::train:
        case Cover::tram: return false;
        default: break;
    }
    y = g.y_on(x, z);
    if ((g.top.at(x, z) & 1) != 0) {
        world.set(x, y - 1, z, world.get(x, y - 2, z));  // a whole block in place of the slab
    }
    return true;
}

void furnish_streets(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    Furniture furniture(world, g);
    std::map<int, std::vector<const Junction*>> clusters;
    for (const Junction& j : s.junctions) {
        clusters[j.cluster].push_back(&j);
    }
    for (const auto& [cluster, joined] : clusters) {
        furniture.junction(joined);
    }
    furniture.name_corners();
    const auto beside = [](const Course& c, float at, float side) {
        const Metres p = c.at(at).at, ahead = c.ahead(at);
        return Metres{p.x - ahead.z * side, p.z + ahead.x * side};
    };
    for (const Course& c : s.courses) {
        for (const Walk& walk : c.walks) {
            for (const float way : {-1.f, 1.f}) {
                if (walk.lights && c.storey == 0) {
                    furniture.lights(beside(c, std::clamp(walk.s + way * 3.5f, 0.f, c.length()), way * (c.half_at(walk.s) + 2)), true);
                }
            }
        }
    }
    std::vector<Metres> lamps;
    for (const Spot& spot : s.tile->spots) {
        if (spot.kind == SpotKind::lamp) {
            lamps.push_back(spot.at);
            furniture.lamp(spot.at);
        } else {
            furniture.thing(spot);
        }
    }
    // The map seldom shows lamps, but every street has them: one every 36 blocks, on alternate sides.
    constexpr float kEvery = 36;
    constexpr double kKnown = 30;
    for (const Course& c : s.courses) {
        if (sort_of(*c.way) != Sort::road || c.storey != 0) {
            continue;
        }
        if (is_country_road(*c.way)) {
            // No lamps out there, but white posts at both edges. Where they stand is invented.
            constexpr float kPosts = 60;
            for (float at = kPosts / 2; at < c.length(); at += kPosts) {
                for (const float way : {-1.f, 1.f}) {
                    if (c.mouth_at(at) == nullptr) {
                        furniture.guide_post(beside(c, at, way * (c.half_at(at) + 2.2f)));
                    }
                }
            }
            continue;
        }
        int number = static_cast<int>(c.way->id & 1);
        for (float at = kEvery / 2; at < c.length(); at += kEvery, ++number) {
            const Metres post = beside(c, at, (number % 2 == 0 ? -1.f : 1.f) * (c.half_at(at) + 2));
            if (g.cover.has(column(post.x), column(post.z)) && c.mouth_at(at) == nullptr && std::ranges::none_of(lamps, [&](Metres l) { return distance(l, post) < kKnown; })) {
                furniture.lamp(post);
            }
        }
    }
}

}  // namespace real
