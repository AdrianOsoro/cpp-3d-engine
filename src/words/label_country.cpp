#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <map>
#include <string>
#include <vector>

#include "words/australia.hpp"
#include "words/labels.hpp"
#include "words/letters.hpp"
#include "words/signs.hpp"
#include "words/stories.hpp"

namespace {

constexpr double kVillageEdge = 100;      // from its middle to the name board on each road
constexpr int kDistanceEvery = 300;       // blocks between distance signs along a paved road
constexpr int kFreewayEvery = 420;        // and between the boards along a freeway
constexpr double kBeside = 1.6;           // from a road's edge to a sign beside it
constexpr int kUnevenGround = 4;          // how far the ground beside a road may lie above or below it

class CountryLabels {
public:
    CountryLabels(World& world, const Atlas& atlas)
        : w_(world), atlas_(atlas), rx_(world.x0() / region_size), rz_(world.z0() / region_size), roads_(atlas.roads(rx_, rz_)) {}

    void run() {
        const auto village = atlas_.village(rx_, rz_);
        const std::string name = names::settlement(atlas_, rx_, rz_);
        for (const auto& road : roads_) {
            if (road->kind == RoadKind::paved) {
                if (village) {
                    name_board(*road, *village, name);
                }
                distances(*road);
            } else if (road->kind == RoadKind::freeway) {
                freeway(*road);
            }
        }
        if (village) {
            crossroads(*village, name);
        }
        fill_blanks(w_, atlas_.seed(), name);
    }

private:
    using Points = std::vector<RoadPoint>;

    // The town at one end of a road, or empty.
    std::string town_at(const Highway& road, bool end) const {
        const RoadPoint& p = end ? road.points.back() : road.points.front();
        const double on = end ? 4 : -4;  // a road into a city stops exactly at its edge
        return names::settlement(atlas_, static_cast<int>(std::floor((p.x + p.along_x * on) / region_size)), static_cast<int>(std::floor((p.z + p.along_z * on) / region_size)));
    }

    // The lowest free height near `y` with something firm below it, or 0.
    int foot(int x, int y, int z) const {
        for (int off = 0; off <= kUnevenGround; ++off) {
            for (const int h : {y - off, y + off}) {
                if (w_.inside(x, h, z) && w_.get(x, h, z) == air && w_.get(x, h - 1, z) != air && w_.get(x, h + 1, z) == air) {
                    return h;
                }
            }
        }
        return 0;
    }

    struct Spot {
        int x, y, z;
    };
    // Beside a road, on the kerb side of those who travel it `way` (1 forward, -1 back).
    std::optional<Spot> beside(const RoadPoint& p, RoadKind kind, int way, double out) const {
        const double side = way * kKerbSide * (half_width_of(kind) + out);
        const int x = static_cast<int>(std::floor(p.x - p.along_z * side)), z = static_cast<int>(std::floor(p.z + p.along_x * side));
        const int y = foot(x, static_cast<int>(p.height) + 1, z);
        return y == 0 ? std::nullopt : std::optional(Spot{x, y, z});
    }

    // The side towards travellers who come along `way`.
    static Dir towards_traveller(const RoadPoint& p, int way) { return direction_to(0, 0, -p.along_x * way, -p.along_z * way); }

    void clear_plants(const Spot& at) {
        for (int z = at.z - 2; z <= at.z + 2; ++z) {
            for (int x = at.x - 2; x <= at.x + 2; ++x) {
                for (int h = 0; h <= 3; ++h) {
                    const BlockId id = w_.get(x, at.y + h, z);
                    if (id != air && std::ranges::any_of(kSmallPlants, [&](std::string_view plant) { return w_.state(id).contains(plant); })) {
                        w_.set(x, at.y + h, z, air);
                    }
                }
            }
        }
    }

    void name_board(const Highway& road, const Village& village, const std::string& name) {
        const auto away = [&](const RoadPoint& p) { return std::hypot(p.x - village.x, p.z - village.z); };
        // Only roads that begin or end here.
        const bool begins = away(road.points.front()) < 20, ends = away(road.points.back()) < 20;
        if (!begins && !ends) {
            return;
        }
        const int count = static_cast<int>(road.points.size());
        const std::uint64_t place = names::at(atlas_.seed(), rx_, 2, rz_);
        Rng rng(place);
        const std::string twin = names::village(atlas_.seed(), rx_ + 7, rz_ - 5);
        const bool real = names::australia::is_here(rx_, rz_);
        // Nothing is claimed about real towns.
        const std::vector<Lines> notices = real ? std::vector<Lines>{{"Welcome", "to"}, {name}, {"Please", "drive slowly"},
                                                                     {"Drowsy?", "Take a break"}, {"Wildlife", "next 5 km"}, {"Take your", "rubbish home"}}
                                                : std::vector<Lines>{{"Welcome", "to"}, {name}, {"Please", "drive slowly"},
                                         {"Founded", std::format("in {}", rng.pick(780, 1420))}, {"Twinned with", twin}, {std::format("{} people", rng.pick(38, 160)), std::format("{} sheep", rng.pick(90, 700))}};
        for (int i = 0; i < count; ++i) {
            const RoadPoint& p = road.points[static_cast<std::size_t>(begins ? i : count - 1 - i)];
            if (away(p) < kVillageEdge || p.carried != Carried::ground) {
                continue;
            }
            if (away(p) > kVillageEdge + 60) {
                return;
            }
            const int in = begins ? -1 : 1;  // the way that leads into the village
            const auto at = beside(p, road.kind, in, kBeside + 1);
            if (!at) {
                continue;
            }
            clear_plants(*at);
            const Dir faces = towards_traveller(p, in);
            if (!notice_board(w_, at->x, at->y, at->z, faces, notices, 3, {"spruce", Dye::white, true})) {
                continue;
            }
            for (int h = 1; h <= 2; ++h) {
                hang_sign(w_, at->x - dx(faces), at->y + h, at->z - dz(faces), opposite(faces), h == 2 ? Lines{"Goodbye from", name} : Lines{"Come back soon!"}, {"spruce", Dye::white, true});
            }
            return;
        }
    }

    // How far it is to both ends, for travellers of both ways.
    void distances(const Highway& road) {
        const std::array towns{town_at(road, false), town_at(road, true)};
        for (std::size_t i = 0; i < road.points.size(); ++i) {
            const RoadPoint& p = road.points[i];
            const bool here = static_cast<int>(p.travelled) % kDistanceEvery == kDistanceEvery / 2 && (i == 0 || static_cast<int>(road.points[i - 1].travelled) != static_cast<int>(p.travelled));
            if (!here || p.carried != Carried::ground) {
                continue;
            }
            for (const int way : {-1, 1}) {
                const std::string& ahead = towns[way > 0 ? 1 : 0];
                const std::string& behind = towns[way > 0 ? 0 : 1];
                const double left = way > 0 ? road.points.back().travelled - p.travelled : p.travelled;
                const auto at = beside(p, road.kind, way, kBeside);
                if (!at || ahead.empty() || left < kVillageEdge + 40) {
                    continue;  // nearly there: the name board is in sight
                }
                clear_plants(*at);
                stand_sign(w_, at->x, at->y, at->z, towards_traveller(p, way), {ahead, distance_text(left)}, {"birch", Dye::black, true},
                           behind.empty() ? Lines{} : Lines{behind, distance_text(road.points.back().travelled - left)});
            }
        }
    }

    // A post at the village's middle that points down every road.
    void crossroads(const Village& village, const std::string& name) {
        std::map<std::string, Direction> known;
        for (const auto& road : roads_) {
            if (road->kind != RoadKind::paved) {
                continue;
            }
            for (const bool end : {false, true}) {
                const RoadPoint& mine = end ? road->points.back() : road->points.front();
                const std::string other = town_at(*road, !end);
                if (std::hypot(mine.x - village.x, mine.z - village.z) > 20 || other.empty() || other == name) {
                    continue;
                }
                // Where the road leads a little way out, not where the town lies as the crow flies.
                const std::size_t step = std::min<std::size_t>(30, road->points.size() - 1);
                const RoadPoint& out = road->points[end ? road->points.size() - 1 - step : step];
                known.try_emplace(other, Direction{direction_to(mine.x, mine.z, out.x, out.z), other, static_cast<int>(road->points.back().travelled)});
            }
        }
        std::vector<Direction> directions;
        for (auto& [town, direction] : known) {
            directions.push_back(std::move(direction));
        }
        if (directions.empty()) {
            return;
        }
        constexpr int kFarthest = 22;
        for (int ring = 5; ring <= kFarthest; ++ring) {
            for (int side_z = -ring; side_z <= ring; ++side_z) {
                for (int side_x = -ring; side_x <= ring; side_x += std::abs(side_z) == ring ? 1 : 2 * ring) {
                    const int x = static_cast<int>(village.x) + side_x, z = static_cast<int>(village.z) + side_z;
                    const int y = foot(x, static_cast<int>(village.ground) + 1, z);
                    if (y == 0 || on_road(x, z)) {
                        continue;
                    }
                    if (finger_post(w_, x, y, z, directions)) {
                        return;
                    }
                }
            }
        }
    }

    bool on_road(int x, int z) const {
        constexpr double kClear = 1;
        return std::ranges::any_of(roads_, [&](const auto& road) {
            return x > road->x0 && x < road->x1 && z > road->z0 && z < road->z1 && std::ranges::any_of(road->points, [&](const RoadPoint& p) {
                return std::hypot(p.x - x - 0.5, p.z - z - 0.5) < half_width_of(road->kind) + kClear;
            });
        });
    }

    // Tall boards with the freeway's number, and what lies ahead: blue ones, or green with yellow numbers as in Victoria.
    void freeway(const Highway& road) {
        const RoadPoint& from = road.points.front();
        const bool runs_east = std::abs(road.points.back().x - from.x) > std::abs(road.points.back().z - from.z);
        const int from_rx = static_cast<int>(std::floor(from.x / region_size)), from_rz = static_cast<int>(std::floor(from.z / region_size));
        const std::string number = names::freeway(from_rx, from_rz, runs_east);
        const std::string_view real = names::australia::freeway_name(from_rx, from_rz, runs_east);
        const std::array towns{town_at(road, false), town_at(road, true)};
        const Mix face(w_.id(real.empty() ? "blue_concrete" : "green_concrete")), white(w_.id("white_concrete")), ink(w_.id(real.empty() ? "white_concrete" : "yellow_concrete"));
        const BlockId post = w_.id("light_gray_concrete");
        const int width = letters_width(number) + 4;
        constexpr int kUnder = 3, kHigh = kLetterHeight + 5;  // free height below the board, and the board's own
        for (std::size_t i = 1; i < road.points.size(); ++i) {
            const RoadPoint& p = road.points[i];
            if (static_cast<int>(p.travelled) % kFreewayEvery != kFreewayEvery / 2 || static_cast<int>(road.points[i - 1].travelled) == static_cast<int>(p.travelled) || p.carried != Carried::ground) {
                continue;
            }
            for (const int way : {-1, 1}) {
                const std::string& ahead = towns[way > 0 ? 1 : 0];
                const auto at = beside(p, road.kind, way, 3 + width / 2.0);
                if (!at || ahead.empty()) {
                    continue;
                }
                const Dir faces = towards_traveller(p, way), along = right_of_reader(faces);
                const int y = static_cast<int>(p.height) + 1;
                const int left = -(width / 2);
                bool room = true;
                for (int side = left; side < left + width; ++side) {
                    for (int h = 0; h < kHigh + 1; ++h) {
                        for (int out = 0; out <= 1; ++out) {
                            const int bx = at->x + dx(along) * side + dx(faces) * out, bz = at->z + dz(along) * side + dz(faces) * out;
                            room = room && w_.inside(bx, y + kUnder + h, bz) && w_.get(bx, y + kUnder + h, bz) == air;
                        }
                    }
                }
                if (!room) {
                    continue;
                }
                for (int side = left; side < left + width; ++side) {
                    const int bx = at->x + dx(along) * side, bz = at->z + dz(along) * side;
                    for (int h = 0; h < kHigh; ++h) {
                        const bool rim = side == left || side == left + width - 1 || h == 0 || h == kHigh - 1;
                        w_.set(bx, y + kUnder + h, bz, rim ? white.main() : face.main());
                    }
                    if (side == left + 1 || side == left + width - 2) {
                        for (int h = y + kUnder - 1; h > y - 12 && w_.get(bx, h, bz) != post; --h) {
                            const BlockId there = w_.get(bx, h, bz);
                            if (there != air && is_ground(there)) {
                                break;
                            }
                            w_.set(bx, h, bz, post);
                        }
                    }
                }
                const int start = left + 2;
                big_letters(w_, at->x + dx(along) * start + dx(faces), y + kUnder + 3, at->z + dz(along) * start + dz(faces), faces, number, ink);
                const double to_go = way > 0 ? road.points.back().travelled - p.travelled : p.travelled;
                const std::array<Lines, 3> plates{real.empty() ? Lines{"Next town:"} : wrapped(real), Lines{ahead}, Lines{distance_text(to_go)}};
                for (int n = 0; n < 3; ++n) {
                    const int side = left + width / 2 - 1 + n;
                    hang_sign(w_, at->x + dx(along) * side + dx(faces), y + kUnder + 1, at->z + dz(along) * side + dz(faces), faces, plates[static_cast<std::size_t>(n)], night_sign());
                }
            }
        }
    }

    bool is_ground(BlockId id) const {
        return std::ranges::none_of(kSmallPlants, [&](std::string_view plant) { return w_.state(id).contains(plant); });
    }

    static constexpr std::array<std::string_view, 12> kSmallPlants{"short_grass", ":fern", "poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "_tulip", "dead_bush", "wildflowers", "leaf_litter"};

    World& w_;
    const Atlas& atlas_;
    int rx_, rz_;
    std::vector<std::shared_ptr<const Highway>> roads_;
};

}  // namespace

void label_country(World& world, const Atlas& atlas) { CountryLabels(world, atlas).run(); }
