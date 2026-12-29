// Decks and tunnels: the storeys of the street map above and below the ground.
#include "real/arches.hpp"
#include "real/streets.hpp"

namespace real {

namespace {

constexpr int kNone = -10000;

float phase(float v, float period) {
    const float rest = std::fmod(v, period);
    return rest < 0 ? rest + period : rest;
}

struct Deck {
    Cover cover = Cover::green;
    const Course* course = nullptr;  // null: no deck here
    float s = 0;
    int halves = 0;
};

// What of this storey lies on a column. `wide` widens everything, for walls and parapets.
Deck deck_at(const Survey& s, const Storey& storey, int x, int z, float wide) {
    Deck best;
    const auto take = [&](Sort sort, Cover on, Cover beside) {
        const Near* near = best.course == nullptr ? storey.find(sort, x, z) : nullptr;
        if (near == nullptr) {
            return;
        }
        const Course& course = s.courses[static_cast<std::size_t>(near->course)];
        constexpr float kWalkway = 4, kShoulder = 1, kTrackside = 0.6f;
        const float edge = sort == Sort::road ? std::clamp(skirt_of(course, near->side), kShoulder, kWalkway) : sort == Sort::train || sort == Sort::tram ? kTrackside : 0;
        if (near->out <= edge + wide) {
            const Sample at = course.at(near->s);
            const bool sunk = at.in_road || (near->out <= 0 && sort_of(*course.way) == Sort::road);
            best = {near->out <= 0 ? on : sort == Sort::road && near->out <= 1 ? Cover::kerb : beside, &course, near->s, half_blocks(at.base + at.raise) - (sunk ? kKerbHalves : 0)};
        }
    };
    // What people drive on goes before what they walk on; within the wider part whatever is really there goes first.
    for (const float extra : {0.f, wide}) {
        wide = extra;
        take(Sort::road, Cover::road, Cover::footpath);
        take(Sort::lane, Cover::lane, Cover::footpath);
        take(Sort::train, Cover::train, Cover::footpath);
        take(Sort::tram, Cover::tram, Cover::footpath);
        take(Sort::path, Cover::path, Cover::path);
    }
    return best;
}

}  // namespace

void lay_bridges(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    const Surfaces surfaces(world, s);
    const BlockId beam = world.id("smooth_stone"), rail = world.id("iron_bars"), wall = world.id("andesite_wall"), timber = world.id("dark_oak_planks"), pile = world.id("spruce_log[axis=y]");
    const Mix concrete = world.mix({{"light_gray_concrete", 5}, {"andesite", 1}});
    Field<int> decks(s.x0, s.z0, kPad, kNone);  // the highest so far
    const std::vector<RiverBridge> known = river_bridges(s);
    for (const auto& [number, storey] : s.storeys) {
        if (number <= 0) {
            continue;
        }
        Field<int> own(s.x0, s.z0, kPad, kNone);
        for (int z = own.z0(); z < own.z0() + own.side(); ++z) {
            for (int x = own.x0(); x < own.x0() + own.side(); ++x) {
                if (const Deck deck = deck_at(s, storey, x, z, 0); deck.course != nullptr) {
                    own.at(x, z) = deck.halves;
                }
            }
        }
        // Roadway, tracks and footways of one bridge are ways of their own; the narrow gaps between them are paved over.
        Field<std::uint8_t> filled(s.x0, s.z0, kPad, 0);
        constexpr int kGap = 3;
        const Field<int> bare = own;
        for (int z = own.z0() + kGap; z < own.z0() + own.side() - kGap; ++z) {
            for (int x = own.x0() + kGap; x < own.x0() + own.side() - kGap; ++x) {
                if (bare.at(x, z) != kNone) {
                    continue;
                }
                for (const auto& [ox, oz] : {std::pair{1, 0}, {0, 1}, {1, 1}, {1, -1}}) {
                    int one = kNone, two = kNone;
                    for (int k = kGap; k >= 1; --k) {
                        one = std::max(one, bare.at(x + k * ox, z + k * oz));
                        two = std::max(two, bare.at(x - k * ox, z - k * oz));
                    }
                    if (one != kNone && two != kNone && std::abs(one - two) <= 3) {
                        own.at(x, z) = std::max({own.at(x, z), one, two});
                        filled.at(x, z) = 1;
                    }
                }
            }
        }
        for (int z = world.z0(); z < world.z0() + region_size; ++z) {
            for (int x = world.x0(); x < world.x0() + region_size; ++x) {
                const bool rim = own.at(x, z) == kNone, filler = filled.at(x, z) != 0;
                constexpr float kRim = 1.4f;  // no gap where a slanted parapet steps sideways
                Deck deck = deck_at(s, storey, x, z, rim ? kRim : filler ? kGap + 1.f : 0);
                if (filler) {
                    deck.cover = Cover::kerb;
                    deck.halves = own.at(x, z);
                }
                if (deck.course == nullptr) {
                    continue;
                }
                const Way& way = *deck.course->way;
                const bool pier = way.kind == WayKind::pier, slim = pier || way.kind == WayKind::footway || way.kind == WayKind::cycleway;
                const Cover below = g.cover.at(x, z);
                const bool wet = below == Cover::water;
                int halves = deck.halves;
                if (rim) {
                    halves = kNone;
                    for (int dz = -1; dz <= 1; ++dz) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            halves = std::max(halves, own.at(x + dx, z + dz));
                        }
                    }
                    // Where the bridge comes ashore, or another deck lies alongside, no parapet bars the way.
                    const int land = wet ? kNone : g.top.at(x, z);
                    if (halves == kNone || land >= halves - 3 || decks.at(x, z) >= halves - 3 || pier) {
                        continue;
                    }
                    // The ramp of a footbridge often runs close along a tram track: no parapet reaches into the tram.
                    constexpr float kBody = 1.6f;  // to the middle of the last block that its side touches
                    constexpr int kTram = 5;       // from the rails up, with room for a ramp that lies half a block lower
                    const Near* tram = s.storeys.at(0).find(Sort::tram, x, z);
                    if (tram != nullptr && std::abs(tram->side) < kBody && kSea + Ground::floor_half(halves) < g.y_on(x, z) + kTram) {
                        continue;
                    }
                }
                const int y = kSea + Ground::floor_half(halves), ground = kSea + Ground::floor_half(g.top.at(x, z)), thick = slim ? 1 : 2;
                // No crawl space where the deck leaves the bank.
                const bool solid = !wet && y - ground <= 3;
                for (int k = 1; k < (solid ? y - ground : thick); ++k) {
                    world.set(x, y - k, z, pier ? timber : beam);
                }
                constexpr float kEdge = 3;
                const RiverBridge* shaped = number == 1 && wet && !pier ? bridge_at(known, x, z, kEdge) : nullptr;
                if (shaped != nullptr) {
                    build_under(world, *shaped, x, z, y - thick, rim);
                }
                if (rim) {
                    const int foot = y + 1 + (halves & 1);
                    for (int py = y; py < foot; ++py) {
                        world.set(x, py, z, shaped != nullptr && shaped->style->form == BridgeStyle::girders ? world.id("polished_deepslate") : beam);
                    }
                    world.set(x, foot, z, shaped != nullptr ? world.id(shaped->style->parapet) : slim || way.kind == WayKind::train ? rail : wall);
                    continue;
                }
                constexpr int kClear = 5;
                for (int k = 1; k <= kClear; ++k) {
                    world.set(x, y + k, z, air);
                }
                pave(world, x, z, halves, surfaces.at(storey, deck.cover, x, z));
                // Piers stand clear of whatever passes below.
                const Near* near = storey.find(sort_of(way), x, z);
                const bool free = wet || below == Cover::green || below == Cover::footpath || below == Cover::strip;
                const float every = slim ? 12 : 26, half = deck.course->half_at(deck.s), off = near == nullptr ? 100 : std::abs(near->side);
                const bool stands = phase(deck.s + every / 2, every) < (slim ? 1 : 2.2f) && (slim ? off > half - 1.2f && off <= half : off < std::max(1.f, half * 0.7f));
                if (free && stands && shaped == nullptr) {
                    constexpr int kFooting = 8;
                    for (int py = y - thick; py > (wet ? ground - kFooting : ground); --py) {
                        const BlockId there = world.get(x, py, z);
                        if (there != air && !world.state(there).starts_with("minecraft:water")) {
                            break;
                        }
                        world.set(x, py, z, pier ? pile : concrete.at(x, py, z));
                    }
                }
            }
        }
        for (std::size_t i = 0; i < own.cells().size(); ++i) {
            decks.cells()[i] = std::max(decks.cells()[i], own.cells()[i]);
        }
    }
    for (const RiverBridge& b : known) {
        const Metres middle{b.from.x + b.ahead.x * b.length / 2, b.from.z + b.ahead.z * b.length / 2};
        const int x = column(middle.x), z = column(middle.z);
        // The deck's height in the middle, from its own way, so that both regions of a border agree.
        for (const Course& c : s.courses) {
            if (c.storey == 1 && c.way->name == b.style->street && c.length() > b.length / 2) {
                float nearest = 0;
                double best = 1e9;
                for (const Sample& p : c.samples) {
                    if (const double d = distance(p.at, {x + 0.5, z + 0.5}); d < best) {
                        best = d;
                        nearest = p.s;
                    }
                }
                const Sample at = c.at(nearest);
                build_pier_heads(world, b, kSea + Ground::floor_half(half_blocks(at.base + at.raise)));
                break;
            }
        }
    }
}

void lay_tunnels(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    const Surfaces surfaces(world, s);
    const BlockId lining = world.id("light_gray_concrete"), lamp = world.id("sea_lantern");
    constexpr int kHigh = 5, kLow = 3;
    // First all walls, then all insides, so that tunnels that meet open into each other.
    for (const bool inside : {false, true}) {
        for (const auto& [number, storey] : s.storeys) {
            if (number >= 0) {
                continue;
            }
            for (int z = world.z0(); z < world.z0() + region_size; ++z) {
                for (int x = world.x0(); x < world.x0() + region_size; ++x) {
                    constexpr float kWall = 1.5f;
                    const Deck deck = deck_at(s, storey, x, z, inside ? 0 : kWall);
                    if (deck.course == nullptr) {
                        continue;
                    }
                    const int y = kSea + Ground::floor_half(deck.halves), ground = kSea + Ground::floor_half(g.top.at(x, z));
                    // At its mouth, and beside it, the ground may already lie as low as the tunnel: there it has no roof, and the
                    // other carriageway in the open cutting stays as it is.
                    if (ground <= y + kLow + 1) {
                        const Cover above = g.cover.at(x, z);
                        if (above == Cover::road || above == Cover::lane || (above != Cover::green && deck.cover != Cover::road && deck.cover != Cover::lane)) {
                            continue;
                        }
                        for (int py = inside ? y + 1 : y - 1; py <= (inside ? y + kHigh : ground); ++py) {
                            world.set(x, py, z, inside ? air : lining);
                        }
                        if (inside) {
                            pave(world, x, z, deck.halves, surfaces.at(storey, deck.cover, x, z));
                        }
                        continue;
                    }
                    // What lies above keeps its surface and one block below it.
                    const int roof = std::min(y + (sort_of(*deck.course->way) == Sort::path ? kLow : kHigh) + 1, ground - 1);
                    if (!inside) {
                        for (int py = y - 1; py <= roof; ++py) {
                            world.set(x, py, z, lining);
                        }
                        continue;
                    }
                    for (int py = y + 1; py < roof; ++py) {
                        world.set(x, py, z, air);
                    }
                    pave(world, x, z, deck.halves, surfaces.at(storey, deck.cover, x, z));
                    const Near* near = storey.find(sort_of(*deck.course->way), x, z);
                    if (near != nullptr && std::abs(near->side) < 0.5f && phase(near->s, 10) < 1) {
                        world.set(x, roof, z, lamp);
                    }
                }
            }
        }
    }
}

}  // namespace real
