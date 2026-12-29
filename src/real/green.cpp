#include "real/green.hpp"

#include <array>

#include "aussie/plants.hpp"
#include "real/freeways.hpp"
#include "real/lanes.hpp"
#include "real/pitches.hpp"
#include "real/shapes.hpp"
#include "real/streets.hpp"
#include "real/trees.hpp"
#include "real/spans.hpp"

namespace real {

namespace {

using aussie::Plant;

const Area* area_at(const Survey& s, int x, int z) {
    const int index = s.area.at(x, z);
    return index < 0 ? nullptr : &s.tile->areas[static_cast<std::size_t>(index)];
}

}  // namespace

namespace {

constexpr int kGarden = 12;  // blocks from a house to the end of its garden
constexpr std::string_view kOpenBush = "open bush";  // the tiles' word for a reserve that the map does not describe further

// Whether a building stands about this near, looked for in eight directions.
bool house_within(const Survey& s, int x, int z, int reach) {
    for (int out = std::min(reach, 2); out <= reach; out += 2) {
        for (int oz = -out; oz <= out; oz += out) {
            for (int ox = -out; ox <= out; ox += out) {
                if (s.built.has(x + ox, z + oz) && s.built.at(x + ox, z + oz) != 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

}  // namespace

void lay_areas(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    const auto& areas = s.tile->areas;
    const BlockId grass = world.id("grass_block[snowy=false]"), coarse = world.id("coarse_dirt"), podzol = world.id("podzol[snowy=false]"), mud = world.id("mud"), asphalt = world.id("gray_concrete");
    const BlockId white = world.id("white_concrete"), stone = world.id("smooth_stone"), andesite = world.id("andesite"), sand = world.id("sand"), sandstone = world.id("sandstone"), bark = world.id("rooted_dirt");
    const BlockId orange = world.id("orange_terracotta"), blue = world.id("light_blue_terracotta"), tuff = world.id("polished_tuff");
    const BlockId short_grass = world.id("short_grass"), fern = world.id("fern"), shrub = world.id("azalea_leaves[distance=7,persistent=true,waterlogged=false]"), vine = world.id("oak_leaves[distance=7,persistent=true,waterlogged=false]");
    const std::array flowers{world.id("dandelion"), world.id("azure_bluet"), world.id("oxeye_daisy"), world.id("cornflower"), world.id("red_tulip"), world.id("white_tulip")};
    const Pitches pitches(world);
    std::map<int, Frame> frames;
    for (std::size_t i = 0; i < areas.size(); ++i) {
        if (areas[i].kind == AreaKind::pitch || areas[i].kind == AreaKind::playground || areas[i].kind == AreaKind::vineyard) {
            frames[static_cast<int>(i)] = frame_of(areas[i].outline.outer);
        }
    }
    const Storey& ground = s.storeys.at(0);
    for (int z = world.z0(); z < world.z0() + region_size; ++z) {
        for (int x = world.x0(); x < world.x0() + region_size; ++x) {
            if (g.cover.at(x, z) != Cover::green) {
                continue;
            }
            const int y = kSea + Ground::floor_half(g.top.at(x, z)), index = s.area.at(x, z);
            const double chance = unit_at(0x6ee, x, 0, z), wild = noise2(0x3a1, x / 9.0, z / 9.0);
            BlockId top = grass, above = air;
            const auto meadow = [&](double thick) { above = chance < thick * (0.4 + wild) ? short_grass : air; };
            constexpr double kLawn = 0.08;
            // Ground that the map does not describe: gardens between houses, rough grass elsewhere.
            const auto plain = [&](int px, int pz) {
                constexpr double kRough = 0.25, kBed = 0.12, kBush = 0.015;
                if (!in_city(px, pz) && !house_within(s, px, pz, kGarden)) {
                    meadow(kRough);
                } else if (house_within(s, px, pz, 2)) {
                    if (chance < kBed) {  // low, so that no door is blocked
                        above = flowers[static_cast<std::size_t>(hash_at(0xf10, column(px / 5.0), 0, column(pz / 5.0)) % flowers.size())];
                    }
                } else if (chance > 1 - kBush) {
                    above = shrub;
                } else {
                    meadow(kLawn);
                }
            };
            if (index < 0) {
                top = s.to_water.at(x, z) < 3 && wild > 0.55 ? coarse : grass;
                plain(x, z);
            } else {
                const Area& area = areas[static_cast<std::size_t>(index)];
                double u = 0, v = 0;
                bool edge = false;
                const auto frame = frames.find(index);
                if (frame != frames.end()) {
                    const Frame& f = frame->second;
                    const double px = x + 0.5 - f.middle.x, pz = z + 0.5 - f.middle.z;
                    u = px * f.ux + pz * f.uz;
                    v = pz * f.ux - px * f.uz;
                    for (const Dir d : all_dirs) {
                        edge = edge || s.area.at(x + dx(d), z + dz(d)) != index;
                    }
                }
                switch (area.kind) {
                    case AreaKind::pitch: top = pitches.at(area.sport, frame->second, u, v, edge); break;
                    case AreaKind::playground: top = edge ? stone : wild > 0.55 ? orange : wild > 0.4 ? blue : bark; break;
                    case AreaKind::parking: {
                        // Bays stand at right angles to the aisles.
                        constexpr float kBay = 3, kDeep = 5.5f;
                        const Near* lane = ground.find(Sort::lane, x, z);
                        top = lane != nullptr && lane->out > 0 && lane->out < kDeep && std::fmod(lane->s, kBay) < 1 ? white : asphalt;
                        break;
                    }
                    case AreaKind::plaza: top = in_city(x, z) ? tuff : stone; break;
                    case AreaKind::beach:
                    case AreaKind::sand: top = sand; break;
                    case AreaKind::bare_rock:
                    case AreaKind::quarry: top = andesite; break;
                    case AreaKind::railway_land: top = chance < 0.35 ? andesite : coarse; break;
                    case AreaKind::forest:
                        top = wild > 0.6 ? podzol : wild < 0.25 ? coarse : grass;
                        above = chance < 0.12 ? short_grass : chance < 0.2 ? fern : air;
                        break;
                    case AreaKind::residential: plain(x, z); break;
                    case AreaKind::scrub:
                    case AreaKind::heath:
                        if (area.sport == kOpenBush) {
                            above = chance < 0.01 ? shrub : chance < 0.3 ? short_grass : air;
                            break;
                        }
                        top = wild > 0.6 ? coarse : grass;
                        above = chance < 0.07 ? shrub : chance < 0.3 ? short_grass : air;
                        break;
                    case AreaKind::wetland:
                        top = wild > 0.5 ? mud : grass;
                        above = chance < 0.45 ? short_grass : air;
                        break;
                    case AreaKind::garden:
                        if (chance < wild * 0.1) {
                            above = flowers[static_cast<std::size_t>(hash_at(0xf10, column(x / 5.0), 0, column(z / 5.0)) % flowers.size())];
                        }
                        break;
                    case AreaKind::farmland: meadow(0.5); break;
                    case AreaKind::vineyard: above = column(v) % 3 == 0 ? vine : air; break;
                    case AreaKind::golf: break;
                    default: meadow(kLawn);
                }
            }
            world.set(x, y, z, top);
            if (top == sand) {
                world.set(x, y - 1, z, sandstone);
            }
            if (above != air && (top == grass || top == podzol)) {
                world.set(x, y + 1, z, above);
            }
        }
    }
    for (const auto& [index, frame] : frames) {
        const Area& area = areas[static_cast<std::size_t>(index)];
        if (area.kind == AreaKind::pitch) {
            set_up_pitch(world, g, area.sport, frame);
        } else if (area.kind == AreaKind::playground && frame.width >= 5) {
            set_up_playground(world, g, frame);
        }
    }
}

namespace {

class Planter {
public:
    Planter(World& world, const Ground& g) : world_(world), g_(g), s_(*g.survey), seed_(stream_seed(1, "real trees")), known_(s_.x0, s_.z0, kPad, 0), wired_(s_.x0, s_.z0, kPad, 0), wires_(tram_wires(s_, g_)) {
        // A stadium's field stays a field, whatever park the map puts it in.
        for (const Building& b : s_.tile->buildings) {
            constexpr double kWide = 90;
            for (const Line& hole : b.outline.holes) {
                const auto [low, high] = std::ranges::minmax(hole, {}, &Metres::x);
                if ((b.sort == "stadium" || b.sort == "grandstand") && b.from < 3 && high.x - low.x > kWide) {
                    stadiums_.push_back(hole);
                }
            }
        }
        constexpr int kTrunk = 2;
        along_wires([&](int x, int, int z, SpanKind kind) {
            for (int oz = -kTrunk; oz <= kTrunk && kind == SpanKind::holder; ++oz) {
                for (int ox = -kTrunk; ox <= kTrunk; ++ox) {
                    if (wired_.has(x + ox, z + oz)) {
                        wired_.at(x + ox, z + oz) = 1;
                    }
                }
            }
        });
    }

    void mapped();
    void woods();
    void along_streets();
    void trim();

private:
    static constexpr int kReach = 12;  // no crown is wider

    bool fits(int x, int z, bool mapped) const {
        if (!g_.cover.has(x - 1, z - 1) || !g_.cover.has(x + 2, z + 2) || wired_.at(x, z) != 0) {
            return false;
        }
        if (std::ranges::any_of(stadiums_, [&](const Line& field) { return inside(field, {x + 0.5, z + 0.5}); })) {
            return false;
        }
        // Old trees have trunks two blocks wide.
        for (const auto& [ox, oz] : {std::pair{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
            if (brushes_cars(s_, x + ox, z + oz)) {
                return false;
            }
        }
        const Cover cover = g_.cover.at(x, z);
        if (cover == Cover::green) {
            const Area* area = area_at(s_, x, z);
            return mapped || area == nullptr || area->kind != AreaKind::pitch;
        }
        return cover == Cover::strip || cover == Cover::island || (mapped && (cover == Cover::footpath || cover == Cover::path || cover == Cover::kerb));
    }
    // Calls use(x, y, z, kind) for the blocks that the wires of trams pass through.
    template <typename Use>
    void along_wires(Use use) const {
        constexpr double kStride = 0.5;
        for (const WireSpan& w : wires_) {
            const double length = std::hypot(w.x1 - w.x0, w.y1 - w.y0, w.z1 - w.z0);
            const int strides = static_cast<int>(length / kStride) + 1;
            for (int i = 0; i <= strides; ++i) {
                const double t = static_cast<double>(i) / strides;
                use(column(std::lerp(w.x0, w.x1, t)), column(std::lerp(w.y0, w.y1, t)), column(std::lerp(w.z0, w.z1, t)), w.kind);
            }
        }
    }
    // Opens the paving for the trunk and gives its height.
    int root(int x, int z) {
        int y = 0;
        const Cover cover = g_.cover.at(x, z);
        stand_on(world_, g_, x, z, y);
        world_.set(x, y, z, air);
        if (cover == Cover::footpath || cover == Cover::path || cover == Cover::kerb) {
            world_.set(x, y - 1, z, world_.id("rooted_dirt"));
        }
        return y;
    }

    World& world_;
    const Ground& g_;
    const Survey& s_;
    std::uint64_t seed_;
    Field<std::uint8_t> known_;  // columns near a tree of the map
    Field<std::uint8_t> wired_;  // columns near a pole of the trams or the wire it holds: no trunk
    std::vector<WireSpan> wires_;
    std::vector<Line> stadiums_;  // their fields
};

void Planter::mapped() {
    for (const Spot& spot : s_.tile->spots) {
        const int x = column(spot.at.x), z = column(spot.at.z);
        if (spot.kind != SpotKind::tree || !g_.cover.has(x - 5, z - 5) || !g_.cover.has(x + 5, z + 5)) {
            continue;
        }
        // The roads have a guessed width, so a tree at the kerb may seem to stand in the road: it steps aside.
        constexpr int kAside = 3, kAround = 10;
        int at_x = x, at_z = z;
        double best = 1e6;
        for (int oz = -kAside; oz <= kAside; ++oz) {
            for (int ox = -kAside; ox <= kAside; ++ox) {
                const double d = std::hypot(ox, oz);
                if (d < best && fits(x + ox, z + oz, true)) {
                    best = d;
                    at_x = x + ox;
                    at_z = z + oz;
                }
            }
        }
        for (int oz = -kAround; oz <= kAround; ++oz) {
            for (int ox = -kAround; ox <= kAround; ++ox) {
                if (known_.has(x + ox, z + oz)) {
                    known_.at(x + ox, z + oz) = 1;
                }
            }
        }
        if (best < 1e6) {
            grow_named(world_, at_x, root(at_x, at_z), at_z, spot.detail.empty() ? spot.name : spot.detail, spot.size, Rng(hash_at(seed_, x, 0, z)));
        }
    }
}

// Woods and parks where the map draws no single trees: one chance in each square of four blocks.
void Planter::woods() {
    constexpr int kCell = 4;
    const auto cell = [](int v) { return column(static_cast<double>(v) / kCell); };
    for (int cz = cell(s_.z0 - kReach); cz <= cell(s_.z0 + region_size + kReach); ++cz) {
        for (int cx = cell(s_.x0 - kReach); cx <= cell(s_.x0 + region_size + kReach); ++cx) {
            Rng rng(hash_at(seed_ ^ 0x77, cx, 0, cz));
            const int x = cx * kCell + rng.pick(0, kCell - 1), z = cz * kCell + rng.pick(0, kCell - 1);
            const Area* area = fits(x, z, false) ? area_at(s_, x, z) : nullptr;
            if (known_.at(x, z) != 0 || !fits(x, z, false)) {
                continue;
            }
            double chance = 0;
            Plant plant = Plant::blue_gum;
            // The verges of a freeway are planted: low in front of the sound wall, tall behind it. Which plants is invented.
            constexpr float kVerge = 24, kLow = 3.5f, kFromWall = 2;
            const Near* road = s_.storeys.at(0).find(Sort::road, x, z);
            if (road != nullptr && road->course >= 0 && road->out < kVerge && is_motorway(*s_.courses[static_cast<std::size_t>(road->course)].way)) {
                constexpr float kStretch = 140;
                const Way& way = *s_.courses[static_cast<std::size_t>(road->course)].way;
                const auto sort = hash_at(seed_ ^ 0x79, static_cast<int>(way.id % 1000003), static_cast<int>(road->s / kStretch), road->side > 0 ? 1 : 0) % 4;
                const bool low = road->out > kLow && road->out < kSoundWall - 1, high = road->out > kSoundWall + 1.2f + kFromWall;
                constexpr std::array kTall{Plant::she_oak, Plant::blue_gum, Plant::wattle, Plant::wattle};
                plant = low ? (sort % 2 == 0 ? Plant::bottlebrush : Plant::banksia) : kTall[sort];
                // Every fourth stretch stays open grass.
                if ((low || high) && sort != 3 && !house_within(s_, x, z, 3) && s_.to_water.at(x, z) > 2 && rng.chance(low ? 0.3 : 0.16)) {
                    aussie::grow(world_, x, root(x, z), z, plant, rng);
                }
                continue;
            }
            switch (area == nullptr ? AreaKind::residential : area->kind) {
                case AreaKind::residential:
                    // Back yards: a small tree here and there, clear of the walls.
                    if (!in_city(x, z) && house_within(s_, x, z, kGarden) && !house_within(s_, x, z, 3)) {
                        chance = 0.09;
                        plant = rng.chance(0.3) ? Plant::lemon_tree : rng.chance(0.4) ? Plant::bottlebrush : Plant::street_tree;
                    }
                    break;
                case AreaKind::forest: chance = 0.34; plant = rng.chance(0.2) ? Plant::wattle : rng.chance(0.4) ? Plant::ghost_gum : Plant::blue_gum; break;
                case AreaKind::scrub:
                    if (area->sport == kOpenBush) {
                        chance = 0.05;
                        plant = rng.chance(0.3) ? Plant::ghost_gum : Plant::blue_gum;
                        break;
                    }
                    chance = 0.2; plant = rng.chance(0.5) ? Plant::banksia : Plant::wattle; break;
                case AreaKind::park: chance = 0.022; plant = rng.chance(0.4) ? Plant::red_gum : rng.chance(0.5) ? Plant::blue_gum : Plant::street_tree; break;
                case AreaKind::garden: chance = 0.03; plant = Plant::street_tree; break;
                case AreaKind::golf: chance = 0.02; break;
                case AreaKind::cemetery: chance = 0.012; plant = Plant::street_tree; break;
                case AreaKind::orchard: chance = 0.8; plant = Plant::lemon_tree; break;
                default: break;
            }
            constexpr float kFromRoad = 7, kFromWater = 1.6f;
            if (s_.beyond_road.at(x, z) > kFromRoad && s_.to_water.at(x, z) > kFromWater && rng.chance(chance)) {
                aussie::grow(world_, x, root(x, z), z, plant, rng);
            }
        }
    }
}

// Grass strips of quiet streets, where the map knows no trees.
void Planter::along_streets() {
    constexpr float kEvery = 15;
    constexpr std::array kKinds{Plant::street_tree, Plant::street_tree, Plant::bottlebrush, Plant::blue_gum, Plant::street_tree};
    for (const Course& c : s_.courses) {
        if (!quiet_street(*c.way) || c.storey != 0) {
            continue;
        }
        Rng street(stream_seed(seed_, c.way->name));  // one street, one kind of tree
        const Plant plant = street.of(kKinds);
        for (float at = kEvery / 2; at < c.length(); at += kEvery) {
            for (const float side : {-1.f, 1.f}) {
                const Metres p = c.at(at).at, ahead = c.ahead(at);
                const float off = side * (c.half_at(at) + 2);
                const int x = column(p.x - ahead.z * off), z = column(p.z + ahead.x * off);
                if (known_.has(x, z) && known_.at(x, z) == 0 && wired_.at(x, z) == 0 && g_.cover.at(x, z) == Cover::strip && unit_at(seed_ ^ 5, x, 1, z) < 0.7) {
                    aussie::grow(world_, x, root(x, z), z, plant, Rng(hash_at(seed_ ^ 6, x, 0, z)));
                }
            }
        }
    }
}

// Branches are cut back over roads and tracks, so that a tram passes under them.
void Planter::trim() {
    std::vector<int> grown;  // 1: leaves, 2: wood
    for (const std::string& state : world_.palette().states()) {
        grown.push_back(state.contains("_leaves") ? 1 : state.contains("_wood[") ? 2 : 0);
    }
    for (int z = world_.z0(); z < world_.z0() + region_size; ++z) {
        for (int x = world_.x0(); x < world_.x0() + region_size; ++x) {
            const Cover cover = g_.cover.at(x, z);
            const bool wheels = cover == Cover::road || cover == Cover::lane || cover == Cover::tram || cover == Cover::train || brushes_cars(s_, x, z);
            const bool feet = cover == Cover::footpath || cover == Cover::path || cover == Cover::kerb;
            constexpr int kTram = 5, kHead = 2;
            const int y = g_.y_on(x, z);
            for (int h = 0; h < (wheels ? kTram : feet ? kHead : 0); ++h) {
                const BlockId there = world_.get(x, y + h, z);
                if (there < grown.size() && (grown[there] == 1 || (grown[there] == 2 && wheels))) {
                    world_.set(x, y + h, z, air);
                }
            }
        }
    }
    // And they leave a block of air round the wires.
    along_wires([&](int x, int y, int z, SpanKind) {
        for (int oy = -1; oy <= 1; ++oy) {
            for (int oz = -1; oz <= 1; ++oz) {
                for (int ox = -1; ox <= 1; ++ox) {
                    if (world_.inside(x + ox, y + oy, z + oz)) {
                        const BlockId there = world_.get(x + ox, y + oy, z + oz);
                        if (there < grown.size() && grown[there] != 0) {
                            world_.set(x + ox, y + oy, z + oz, air);
                        }
                    }
                }
            }
        }
    });
}

}  // namespace

void plant_trees(World& world, const Ground& g) {
    Planter planter(world, g);
    planter.mapped();
    planter.woods();
    planter.along_streets();
    planter.trim();
}

}  // namespace real
