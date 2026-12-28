#include "country/lines.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <tuple>

#include "country/industry_kit.hpp"
#include "country/resort.hpp"

namespace industry {

namespace {

constexpr int kSpan = 54;            // between two pylons, more or less
constexpr int kCell = 4;             // of the net that remembers roads
constexpr int kCells = region_size / kCell;
constexpr double kPylonFromRoad = 7;
constexpr int kFromCity = 24;        // from a city's edge to the post in its substation
constexpr double kClearance = 9;     // from the ground to the lowest wire
constexpr int kTallest = 54;
constexpr int kPylon = 36;           // usual height
constexpr int kPole = 9;
constexpr double kPoleSpan = 27, kLongestPoleSpan = 46;

// The three pairs of arms, counted down from the top, and how far they reach.
struct Arm {
    int down, reach;
};
constexpr std::array kArms{Arm{4, 4}, Arm{10, 6}, Arm{16, 4}};
constexpr int kInsulator = 2;

int region_of(double v) { return static_cast<int>(std::floor(v / region_size)); }
double sag_of(double span) { return span * 0.055; }
bool within(const Footprint& f, double x, double z, double margin) { return x > f.x0 - margin && x < f.x1 + margin && z > f.z0 - margin && z < f.z1 + margin; }

// Slow to work out, and every region asks about all its neighbours.
const Coast& coast_of(const Atlas& atlas, int region_x, int region_z) {
    constexpr std::size_t kMost = 1024;
    thread_local std::map<std::tuple<std::uint64_t, int, int>, Coast> known;
    if (known.size() > kMost) {
        known.clear();
    }
    const auto [entry, is_new] = known.try_emplace({atlas.seed(), region_x, region_z});
    if (is_new) {
        entry->second = find_coast(atlas, region_x, region_z);
    }
    return entry->second;
}

}  // namespace

int footing_of(const Post& post) {
    switch (post.kind) {
        case PostKind::pylon:
        case PostKind::corner: return 4;
        case PostKind::substation: return 11;
        case PostKind::outlet:
        case PostKind::pole: return 0;
    }
    return 0;
}

const Lines::Region& Lines::region(int region_x, int region_z) const {
    const auto [entry, is_new] = regions_.try_emplace({region_x, region_z});
    Region& r = entry->second;
    if (!is_new) {
        return r;
    }
    r.sites = sites_in(atlas_, region_x, region_z);
    r.village = atlas_.village(region_x, region_z);
    r.roads = atlas_.roads(region_x, region_z);
    r.built = atlas_.built_up(region_x, region_z);
    const Coast& coast = coast_of(atlas_, region_x, region_z);
    for (const Resort& resort : coast.resorts) {
        std::erase_if(r.roads, [&](const auto& road) { return in_the_way(resort, *road); });
        r.roads.push_back(resort.lane);
        const double ax = resort.wx(0, resort.sea_end), az = resort.wz(0, resort.sea_end);
        const double bx = resort.wx(resort.length - 1, resort.back), bz = resort.wz(resort.length - 1, resort.back);
        r.built.push_back({std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz)});
    }
    if (coast.lighthouse) {
        constexpr int kLighthouse = 16;
        const Lighthouse& light = *coast.lighthouse;
        r.built.push_back({light.x - 1.0 * kLighthouse, light.z - 1.0 * kLighthouse, light.x + 1.0 * kLighthouse, light.z + 1.0 * kLighthouse});
    }
    for (auto& drive : drives_of(atlas_, r.sites)) {
        r.roads.push_back(std::move(drive));
    }
    r.near_road.assign(static_cast<std::size_t>(kCells) * kCells, 0);
    for (const auto& road : r.roads) {
        const double reach = half_width_of(road->kind) + kPylonFromRoad;
        const int cells = static_cast<int>(reach / kCell) + 1;
        for (std::size_t i = 0; i < road->points.size(); i += 2) {
            const double x = road->points[i].x - region_x * region_size, z = road->points[i].z - region_z * region_size;
            const int cx = static_cast<int>(std::floor(x / kCell)), cz = static_cast<int>(std::floor(z / kCell));
            for (int b = std::max(0, cz - cells); b <= std::min(kCells - 1, cz + cells); ++b) {
                for (int a = std::max(0, cx - cells); a <= std::min(kCells - 1, cx + cells); ++a) {
                    r.near_road[static_cast<std::size_t>(b) * kCells + static_cast<std::size_t>(a)] = 1;
                }
            }
        }
    }
    return r;
}

const Lines::Region& Lines::region_at(double x, double z) const { return region(region_of(x), region_of(z)); }

bool Lines::by_road(int x, int z) const {
    const int rx = region_of(x), rz = region_of(z);
    return region(rx, rz).near_road[static_cast<std::size_t>((z - rz * region_size) / kCell) * kCells + static_cast<std::size_t>((x - rx * region_size) / kCell)] != 0;
}

double Lines::trouble_over(int x, int z, const Site* own) const {
    const int rx = region_of(x), rz = region_of(z);
    if ((rx == 0 && rz == 0) || atlas_.city(rx, rz)) {
        return 1000;
    }
    const Region& r = region(rx, rz);
    double trouble = 0;
    for (const Site& site : r.sites) {
        constexpr int kMargin = 9;
        const bool is_own = own != nullptr && site.x0 == own->x0 && site.z0 == own->z0;
        if (!is_own && x > site.x0 - kMargin && x < site.x1 + kMargin && z > site.z0 - kMargin && z < site.z1 + kMargin) {
            trouble += 60;
        }
    }
    for (const Footprint& built : r.built) {
        constexpr double kMargin = 12;
        trouble += within(built, x, z, kMargin) ? 70 : 0;
    }
    constexpr double kVillage = 85;
    if (r.village && std::hypot(x - r.village->x, z - r.village->z) < kVillage) {
        trouble += 25;
    }
    if (atlas_.ground(x, z) < sea_level + 1) {
        trouble += 14;
    }
    return trouble;
}

double Lines::trouble_at(int x, int z) const {
    double trouble = 3 * trouble_over(x, z, nullptr);
    if (by_road(x, z)) {
        trouble += 250;
    }
    const double middle = atlas_.ground(x, z);
    double low = middle, high = middle;
    for (const auto& [a, b] : {std::pair{-4, -4}, std::pair{4, -4}, std::pair{-4, 4}, std::pair{4, 4}}) {
        const double h = atlas_.ground(x + a, z + b);
        low = std::min(low, h);
        high = std::max(high, h);
    }
    if (low < sea_level + 1) {
        trouble += 200;
    }
    trouble += 4 * std::max(0.0, high - low - 3);
    constexpr double kTooHigh = top_y - 60;
    return trouble + (high > kTooHigh ? 300 : 0);
}

std::optional<double> Lines::cost_of(const std::vector<Spot>& corners, const Site* own, const Reach& reach) const {
    constexpr int kShortest = 26, kSample = 12;
    double cost = 50.0 * static_cast<double>(corners.size());
    for (std::size_t i = 1; i < corners.size(); ++i) {
        const Spot a = corners[i - 1], b = corners[i];
        if (b.x < reach.x0 || b.x > reach.x1 || b.z < reach.z0 || b.z > reach.z1) {
            return {};
        }
        const int length = std::abs(b.x - a.x) + std::abs(b.z - a.z);
        if (length < kShortest) {
            return {};
        }
        cost += length + trouble_at(b.x, b.z);
        for (int k = kSample; k < length; k += kSample) {
            cost += trouble_over(a.x + (b.x - a.x) * k / length, a.z + (b.z - a.z) * k / length, own);
        }
    }
    return cost;
}

std::optional<Lines::Route> Lines::route(Spot from, std::optional<Dir> way, const Site* own, const std::vector<Spot>& ends, const Reach& reach) const {
    std::optional<Route> best;
    const auto attempt = [&](const std::array<Spot, 4>& through) {
        std::vector<Spot> corners{from};
        for (std::size_t i = 1; i < through.size(); ++i) {
            const Spot next = through[i], last = corners.back();
            if (next.x == last.x && next.z == last.z) {
                continue;
            }
            // Two legs in one direction are one; one that doubles back makes no sense.
            if (corners.size() > 1) {
                const Spot before = corners[corners.size() - 2];
                if ((before.x == last.x && last.x == next.x) || (before.z == last.z && last.z == next.z)) {
                    if ((last.x - before.x) * (next.x - last.x) < 0 || (last.z - before.z) * (next.z - last.z) < 0) {
                        return;
                    }
                    corners.pop_back();
                }
            }
            corners.push_back(next);
        }
        if (corners.size() < 2) {
            return;
        }
        const int first_x = corners[1].x - from.x, first_z = corners[1].z - from.z;
        if (way && first_x * dx(*way) + first_z * dz(*way) <= 0) {
            return;
        }
        if (const auto cost = cost_of(corners, own, reach); cost && (!best || *cost < best->cost)) {
            best = Route{corners, *cost};
        }
    };
    for (const Spot to : ends) {
        for (const double t : {0.0, 0.12, 0.25, 0.4, 0.5, 0.6, 0.75, 0.88, 1.0}) {
            const int mx = from.x + static_cast<int>(std::lround((to.x - from.x) * t)), mz = from.z + static_cast<int>(std::lround((to.z - from.z) * t));
            attempt({from, Spot{mx, from.z}, Spot{mx, to.z}, to});
            attempt({from, Spot{from.x, mz}, Spot{to.x, mz}, to});
        }
        // Round the outside, when the straight ways are blocked.
        for (const int out : {-160, -100, -50, 50, 100, 160}) {
            attempt({from, Spot{from.x + out, from.z}, Spot{from.x + out, to.z}, to});
            attempt({from, Spot{from.x, from.z + out}, Spot{to.x, from.z + out}, to});
        }
    }
    return best;
}

Lines::LinePtr Lines::raise(const std::vector<Spot>& corners, const Site* own) const {
    auto line = std::make_shared<Line>();
    std::vector<Post>& posts = line->posts;
    const auto add = [&](PostKind kind, int x, int z, int arm_x, int arm_z) {
        posts.push_back({kind, x, z, std::max(sea_level + 1, static_cast<int>(std::floor(atlas_.ground(x + 0.5, z + 0.5)))), kPylon, arm_x, arm_z});
    };
    const auto right_of = [&](std::size_t leg) {
        const int sx = std::clamp(corners[leg + 1].x - corners[leg].x, -1, 1), sz = std::clamp(corners[leg + 1].z - corners[leg].z, -1, 1);
        return Spot{-sz, sx};
    };
    const std::size_t legs = corners.size() - 1;
    for (std::size_t leg = 0; leg < legs; ++leg) {
        const Spot a = corners[leg], b = corners[leg + 1], arm = right_of(leg);
        if (leg == 0) {
            add(own != nullptr ? PostKind::outlet : PostKind::substation, a.x, a.z, arm.x, arm.z);
        }
        const int length = std::abs(b.x - a.x) + std::abs(b.z - a.z), sx = std::clamp(b.x - a.x, -1, 1), sz = std::clamp(b.z - a.z, -1, 1);
        const int count = std::max(1, static_cast<int>(std::lround(static_cast<double>(length) / kSpan)));
        for (int i = 1; i < count; ++i) {
            const int nominal = i * length / count;
            int at = nominal;
            double least = std::numeric_limits<double>::max();
            for (int shift = -16; shift <= 16; shift += 2) {
                const int here = nominal + shift;
                if (here < 12 || here > length - 12) {
                    continue;
                }
                if (const double trouble = trouble_at(a.x + sx * here, a.z + sz * here) + 0.4 * std::abs(shift); trouble < least) {
                    least = trouble;
                    at = here;
                }
            }
            constexpr double kHopeless = 190;  // then the wires go over it in one long span
            if (least < kHopeless) {
                add(PostKind::pylon, a.x + sx * at, a.z + sz * at, arm.x, arm.z);
            }
        }
        if (leg + 1 < legs) {
            const Spot next = right_of(leg + 1);
            add(PostKind::corner, b.x, b.z, arm.x + next.x, arm.z + next.z);
        } else {
            add(PostKind::substation, b.x, b.z, arm.x, arm.z);
        }
    }
    if (own != nullptr) {
        posts.front().foot = own->ground;
    }
    constexpr int kLongestSpan = 150;  // no wire hangs further, so a line that would need it is not built
    for (std::size_t i = 1; i < posts.size(); ++i) {
        if (std::abs(posts[i].x - posts[i - 1].x) + std::abs(posts[i].z - posts[i - 1].z) > kLongestSpan) {
            return nullptr;
        }
    }
    // Where the land between two pylons comes too close to the wires, both grow.
    for (int round = 0; round < 2; ++round) {
        for (std::size_t i = 1; i < posts.size(); ++i) {
            Post& a = posts[i - 1];
            Post& b = posts[i];
            const double span = std::hypot(a.x - b.x, a.z - b.z);
            double missing = 0;
            for (double t = 0.1; t < 0.95; t += 0.1) {
                const double wire = lerp(a.foot + a.height, b.foot + b.height, t) - kArms.back().down - kInsulator - 4 * sag_of(span) * t * (1 - t);
                missing = std::max(missing, atlas_.ground(lerp(a.x, b.x, t), lerp(a.z, b.z, t)) + kClearance - wire);
            }
            for (Post* post : {&a, &b}) {
                post->height = std::min({kTallest, post->height + static_cast<int>(std::ceil(missing)), top_y - 3 - post->foot});
            }
        }
    }
    line->x0 = line->z0 = std::numeric_limits<int>::max();
    line->x1 = line->z1 = std::numeric_limits<int>::min();
    for (const Post& post : posts) {
        constexpr int kMargin = 14;
        line->x0 = std::min(line->x0, post.x - kMargin);
        line->z0 = std::min(line->z0, post.z - kMargin);
        line->x1 = std::max(line->x1, post.x + kMargin);
        line->z1 = std::max(line->z1, post.z + kMargin);
    }
    return line;
}

std::vector<Lines::LinePtr> Lines::from_station(int region_x, int region_z) const {
    const auto [entry, is_new] = stations_.try_emplace({region_x, region_z});
    if (!is_new) {
        return entry->second;
    }
    std::vector<LinePtr> found;
    for (const Site& site : region(region_x, region_z).sites) {
        if (site.kind != SiteKind::power_station) {
            continue;
        }
        // Each neighbour of a city has its own places for a substation, so that no two lines want the same one.
        std::vector<std::pair<const CitySite*, Spot>> ends;
        std::vector<CitySite> cities;
        for (int cz = region_z - 1; cz <= region_z + 1; ++cz) {
            for (int cx = region_x - 1; cx <= region_x + 1; ++cx) {
                if (const auto city = atlas_.city(cx, cz); city && city->character != Character::old_town) {
                    cities.push_back(*city);
                }
            }
        }
        for (const CitySite& city : cities) {
            const int ox = region_x - city.region_x, oz = region_z - city.region_z;
            const int mx = static_cast<int>(city.x), mz = static_cast<int>(city.z), edge = region_size / 2 + kFromCity;
            constexpr int kBeside = 195, kDiagonal = 225;
            if (ox != 0 && oz != 0) {
                ends.push_back({&city, {mx + ox * edge, mz + oz * kDiagonal}});
                ends.push_back({&city, {mx + ox * kDiagonal, mz + oz * edge}});
            } else {
                for (const int side : {-1, 1}) {
                    ends.push_back({&city, ox != 0 ? Spot{mx + ox * edge, mz + side * kBeside} : Spot{mx + side * kBeside, mz + oz * edge}});
                }
            }
        }
        const Reach reach{(region_x - 1) * region_size + 12, (region_z - 1) * region_size + 12, (region_x + 2) * region_size - 12, (region_z + 2) * region_size - 12};
        for (const Outlet& outlet : outlets_of(site)) {
            std::vector<Spot> spots;
            for (const auto& [city, spot] : ends) {
                spots.push_back(spot);
            }
            const auto best = route({outlet.x, outlet.z}, outlet.way, &site, spots, reach);
            if (!best) {
                continue;
            }
            constexpr double kWorst = 2500;
            if (best->cost < kWorst) {
                if (LinePtr line = raise(best->corners, &site)) {
                    found.push_back(std::move(line));
                }
            }
            // The other line goes to another city, or at least to another side of this one.
            const Spot end = best->corners.back();
            const auto used = std::ranges::find_if(ends, [&](const auto& e) { return e.second.x == end.x && e.second.z == end.z; });
            const CitySite* served = used->first;
            if (cities.size() > 1) {
                std::erase_if(ends, [&](const auto& e) { return e.first == served; });
            } else {
                ends.erase(used);
            }
        }
    }
    entry->second = found;
    return found;
}

Lines::LinePtr Lines::between(const CitySite& from, bool east) const {
    const auto [entry, is_new] = trunks_.try_emplace({{from.region_x, from.region_z}, east});
    if (!is_new) {
        return entry->second;
    }
    constexpr int kNext = 2;  // regions from one city to the next
    const auto to = atlas_.city(from.region_x + (east ? kNext : 0), from.region_z + (east ? 0 : kNext));
    if (!to || to->character == Character::old_town || from.character == Character::old_town ||
        unit_at(stream_seed(atlas_.seed(), "trunk lines"), from.region_x, east ? 1 : 0, from.region_z) > 0.6) {
        return nullptr;
    }
    const auto spots = [&](const CitySite& city, int side) {
        constexpr int kAlong = 156;
        const int mx = static_cast<int>(city.x), mz = static_cast<int>(city.z), edge = side * (region_size / 2 + kFromCity);
        return east ? std::vector<Spot>{{mx + edge, mz - kAlong}, {mx + edge, mz + kAlong}} : std::vector<Spot>{{mx - kAlong, mz + edge}, {mx + kAlong, mz + edge}};
    };
    const int rx = from.region_x, rz = from.region_z;
    const Reach reach = east ? Reach{(rx + 1) * region_size + 12, (rz - 1) * region_size + 12, (rx + 2) * region_size - 12, (rz + 2) * region_size - 12}
                             : Reach{(rx - 1) * region_size + 12, (rz + 1) * region_size + 12, (rx + 2) * region_size - 12, (rz + 2) * region_size - 12};
    std::optional<Route> best;
    for (const Spot start : spots(from, 1)) {
        const double trouble = trouble_at(start.x, start.z);
        if (auto found = route(start, std::nullopt, nullptr, spots(*to, -1), reach)) {
            found->cost += trouble;
            if (!best || found->cost < best->cost) {
                best = found;
            }
        }
    }
    constexpr double kWorst = 1100;
    if (best && best->cost < kWorst) {
        entry->second = raise(best->corners, nullptr);
    }
    return entry->second;
}

std::vector<Lines::LinePtr> Lines::beside(const std::shared_ptr<const Highway>& road) const {
    if (road->kind != RoadKind::paved && road->kind != RoadKind::dirt) {
        return {};
    }
    const auto [entry, is_new] = poles_.try_emplace(road.get());
    if (!is_new || road->points.size() < 40) {
        return entry->second;
    }
    const RoadPoint& origin = road->points.front();
    const std::uint64_t own = hash_at(stream_seed(atlas_.seed(), "poles"), static_cast<int>(std::lround(origin.x)), static_cast<int>(road->points.size()), static_cast<int>(std::lround(origin.z)));
    if (own % 3 == 0) {
        return {};
    }
    const int side = own / 3 % 2 == 0 ? 1 : -1;
    std::vector<LinePtr> found;
    std::shared_ptr<Line> line;
    double last = 0, next = 16;
    const auto finish = [&] {
        if (line && line->posts.size() > 1) {
            line->x0 = line->z0 = std::numeric_limits<int>::max();
            line->x1 = line->z1 = std::numeric_limits<int>::min();
            for (const Post& post : line->posts) {
                line->x0 = std::min(line->x0, post.x - 3);
                line->z0 = std::min(line->z0, post.z - 3);
                line->x1 = std::max(line->x1, post.x + 3);
                line->z1 = std::max(line->z1, post.z + 3);
            }
            found.push_back(line);
        }
        line = nullptr;
    };
    for (const RoadPoint& p : road->points) {
        if (p.travelled < next) {
            continue;
        }
        const double off = side * (half_width_of(road->kind) + 1.9);
        const int x = static_cast<int>(std::floor(p.x - p.along_z * off)), z = static_cast<int>(std::floor(p.z + p.along_x * off));
        const int rx = region_of(x), rz = region_of(z);
        bool free = p.carried == Carried::ground && p.height > sea_level + 1 && !(rx == 0 && rz == 0) && !atlas_.city(rx, rz);
        if (free) {
            const Region& here = region(rx, rz);
            for (const Site& site : here.sites) {
                free = free && (x < site.x0 - 2 || x > site.x1 + 2 || z < site.z0 - 2 || z > site.z1 + 2);
            }
            free = free && std::ranges::none_of(here.built, [&](const Footprint& f) { return within(f, x, z, 3); });
            for (const auto& other : here.roads) {
                if (!free || x < other->x0 || x > other->x1 || z < other->z0 || z > other->z1) {
                    continue;
                }
                const double least = half_width_of(other->kind) + 0.9;
                for (const RoadPoint& q : other->points) {
                    if (std::hypot(q.x - x - 0.5, q.z - z - 0.5) < least) {
                        free = false;
                        break;
                    }
                }
            }
            free = free && std::abs(atlas_.ground(x + 0.5, z + 0.5) - p.height) < 12;
        }
        if (!free) {
            next = p.travelled + 3;  // a little further on
            continue;
        }
        if (line && p.travelled - last > kLongestPoleSpan) {
            finish();
        }
        if (!line) {
            line = std::make_shared<Line>();
        }
        const double ax = -p.along_z, az = p.along_x;
        const bool in_x = std::abs(ax) >= std::abs(az);
        line->posts.push_back({PostKind::pole, x, z, static_cast<int>(std::floor(p.height)), kPole, in_x ? (ax > 0 ? 1 : -1) : 0, in_x ? 0 : (az > 0 ? 1 : -1)});
        last = p.travelled;
        next = p.travelled + kPoleSpan;
    }
    finish();
    poles_[road.get()] = found;
    return found;
}

std::vector<Lines::LinePtr> Lines::in(int region_x, int region_z) const {
    std::vector<LinePtr> all;
    if ((region_x == 0 && region_z == 0) || atlas_.city(region_x, region_z)) {
        return all;
    }
    for (int z = region_z - 1; z <= region_z + 1; ++z) {
        for (int x = region_x - 1; x <= region_x + 1; ++x) {
            if (!(x == 0 && z == 0) && !atlas_.city(x, z)) {
                for (LinePtr& line : from_station(x, z)) {
                    all.push_back(std::move(line));
                }
            }
        }
    }
    for (int z = region_z - 3; z <= region_z + 1; ++z) {
        for (int x = region_x - 3; x <= region_x + 1; ++x) {
            if (const auto city = atlas_.city(x, z)) {
                for (const bool east : {true, false}) {
                    if (LinePtr line = between(*city, east)) {
                        all.push_back(std::move(line));
                    }
                }
            }
        }
    }
    for (const auto& road : region(region_x, region_z).roads) {
        for (LinePtr& line : beside(road)) {
            all.push_back(std::move(line));
        }
    }
    const int x0 = region_x * region_size, z0 = region_z * region_size;
    std::erase_if(all, [&](const LinePtr& line) { return line->x1 < x0 || line->x0 >= x0 + region_size || line->z1 < z0 || line->z0 >= z0 + region_size; });
    return all;
}

bool under_wires(const Line& line, int x, int z) {
    if (x < line.x0 || x > line.x1 || z < line.z0 || z > line.z1) {
        return false;
    }
    for (std::size_t i = 1; i < line.posts.size(); ++i) {
        const Post& a = line.posts[i - 1];
        const Post& b = line.posts[i];
        const double reach = a.kind == PostKind::pole ? 3.5 : 9;
        const double ax = b.x - a.x, az = b.z - a.z, squared = ax * ax + az * az;
        const double t = clamp01(((x - a.x) * ax + (z - a.z) * az) / std::max(1.0, squared));
        if (std::hypot(x - a.x - t * ax, z - a.z - t * az) < reach) {
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------- drawing

namespace {

// A wire that hangs between two points. Each cell gets a piece of chain in the direction the wire mostly runs.
void wire(World& w, const Vec3& a, const Vec3& b, double sag) {
    const int ox = b.x - a.x, oy = b.y - a.y, oz = b.z - a.z;
    const int flat = std::max(std::abs(ox), std::abs(oz)), n = std::max(flat, std::abs(oy));
    const BlockId chain = w.id(std::abs(oy) > flat ? "iron_chain[axis=y]" : std::abs(ox) >= std::abs(oz) ? "iron_chain[axis=x]" : "iron_chain[axis=z]");
    for (int i = 0; i <= n; ++i) {
        const double t = static_cast<double>(i) / std::max(1, n);
        w.set_if_air(a.x + static_cast<int>(std::lround(ox * t)), static_cast<int>(std::floor(lerp(a.y, b.y, t) - 4 * sag * t * (1 - t) + 0.5)),
                     a.z + static_cast<int>(std::lround(oz * t)), chain);
    }
}

// From `y` down to whatever is solid there.
void foot(World& w, int x, int y, int z, BlockId block) {
    for (int k = y; k > bottom_y && k > y - 24; --k) {
        const BlockId there = w.get(x, k, z);
        if (there != air && k < y && !w.state(there).contains("water")) {
            break;
        }
        w.set(x, k, z, block);
    }
}

void pylon(World& w, const Post& post) {
    const BlockId leg = w.id("andesite_wall"), brace = w.id("iron_bars"), arm = w.id("light_gray_concrete_slab[type=top]"), plinth = w.id("smooth_stone"),
                  insulator = w.id("brown_terracotta"), chain = w.id("iron_chain[axis=y]"), solid = w.id("light_gray_concrete");
    const int top = post.foot + post.height, waist = post.height * 2 / 5;
    const auto half_at = [&](int y) { return y > post.height - 2 ? 0 : y > waist ? 1 : y > waist / 2 ? 2 : 3; };
    for (const int a : {-3, 3}) {
        for (const int b : {-3, 3}) {
            foot(w, post.x + a, post.foot, post.z + b, plinth);
            w.set(post.x + a, post.foot + 1, post.z + b, plinth);
        }
    }
    for (int y = 1; y <= post.height; ++y) {
        const int h = half_at(y), at = post.foot + y;
        if (h == 0) {
            w.set(post.x, at, post.z, leg);
            continue;
        }
        const bool narrows = half_at(y + 1) != h;
        for (int a = -h; a <= h; ++a) {
            for (int b = -h; b <= h; ++b) {
                const bool corner = std::abs(a) == h && std::abs(b) == h, side = std::abs(a) == h || std::abs(b) == h;
                if (corner && !(y == 1 && h == 3)) {
                    w.set(post.x + a, at, post.z + b, leg);
                } else if (side && !corner) {
                    // Crossed braces; level ones where the tower narrows.
                    const int along = std::abs(a) == h ? b : a, step = y % (2 * h + 2) - h;
                    if (narrows || along == step || along == -step) {
                        w.set(post.x + a, at, post.z + b, brace);
                    }
                }
            }
        }
        if (narrows) {
            w.set(post.x, at, post.z, brace);
        }
    }
    const bool bent = post.arm_x != 0 && post.arm_z != 0;
    for (const Arm& a : kArms) {
        const int y = top - a.down;
        w.set(post.x, y, post.z, solid);
        for (int i = 1; i <= a.reach; ++i) {
            for (const int side : {-1, 1}) {
                const int x = post.x + side * i * post.arm_x, z = post.z + side * i * post.arm_z;
                w.set(x, y, z, arm);
                if (bent) {
                    w.set(x - side * post.arm_x, y, z, arm);
                }
                if (i <= a.reach / 2) {
                    w.set_if_air(x, y + 1, z, brace);
                }
                if (i == a.reach) {
                    w.set(x, y - 1, z, insulator);
                    w.set(x, y - kInsulator, z, chain);
                }
            }
        }
    }
}

// The wires come down into a fenced yard, where the city's own cables begin.
void substation(World& w, const Post& post, bool with_yard) {
    const int ax = std::abs(post.arm_x), az = std::abs(post.arm_z), y = post.foot;
    const auto at = [&](int along_arm, int along_line) { return std::pair{post.x + along_arm * ax + along_line * az, post.z + along_arm * az + along_line * ax}; };
    if (with_yard) {
        const Mix gravel = w.mix({{"gravel", 5}, {"andesite", 2}});
        for (int a = -11; a <= 11; ++a) {
            for (int b = -11; b <= 11; ++b) {
                const auto [x, z] = at(a, b);
                const bool edge = std::abs(a) == 11 || std::abs(b) == 11;
                w.set(x, y, z, edge ? w.id("smooth_stone") : gravel.at(x, y, z));
                for (int k = 1; k <= 8; ++k) {
                    w.set(x, y + k, z, air);
                }
                if (edge && !(b == 11 && a >= 6 && a <= 8)) {
                    const bool post_here = (a + 11) % 5 == 0 && (b + 11) % 5 == 0;
                    for (int k = 1; k <= 2; ++k) {
                        w.set(x, y + k, z, w.id(post_here || std::abs(a) + std::abs(b) == 22 ? "andesite_wall" : "iron_bars"));
                    }
                }
            }
        }
        // Transformers, and a hut with a lamp over its door.
        for (const int a : {-8, -3}) {
            for (int i = 0; i < 4; ++i) {
                for (int k = 0; k < 3; ++k) {
                    for (int h = 1; h <= 3; ++h) {
                        const auto [x, z] = at(a + i - 1, 6 + k);
                        w.set(x, y + h, z, w.id(h == 3 && k != 1 ? "smooth_stone_slab[type=bottom]" : "gray_concrete"));
                    }
                }
            }
            for (const int i : {0, 2}) {
                const auto [x, z] = at(a + i - 1, 7);
                w.set(x, y + 4, z, w.id("brown_terracotta"));
                w.set(x, y + 5, z, w.id("iron_bars"));
            }
        }
        for (int a = 3; a <= 9; ++a) {
            for (int b = -9; b <= -5; ++b) {
                const auto [x, z] = at(a, b);
                const bool wall = a == 3 || a == 9 || b == -9 || b == -5;
                w.set(x, y, z, w.id("smooth_stone"));
                for (int h = 1; h <= 3; ++h) {
                    const bool corner = (a == 3 || a == 9) && (b == -9 || b == -5);
                    w.set(x, y + h, z, !wall || (a == 6 && b == -5 && h < 3) ? air : corner ? w.id("polished_andesite") : w.id(h == 1 ? "stone_bricks" : "white_concrete"));
                }
                w.set(x, y + 4, z, w.id(wall ? "smooth_stone_slab[type=double]" : "smooth_stone_slab[type=bottom]"));
            }
        }
        for (int a = 4; a <= 8; ++a) {
            const auto [x, z] = at(a, -8);
            w.set(x, y + 1, z, w.id("light_gray_concrete"));
            w.set(x, y + 2, z, w.id(a % 2 == 0 ? "waxed_copper_bulb[lit=true,powered=false]" : "iron_block"));
        }
        for (const int h : {1, 2}) {
            const auto [x, z] = at(6, -5);
            const Dir out = az != 0 ? Dir::east : Dir::south;  // the line runs along x when its arms lie along z
            w.set(x, y + h, z, w.id("waxed_copper_door[facing=" + std::string(name_of(opposite(out))) + ",half=" + (h == 1 ? "lower" : "upper") + ",hinge=left,open=false,powered=false]"));
        }
    }
    pylon(w, post);
    for (const Arm& arm : kArms) {
        for (const int side : {-1, 1}) {
            const auto [x, z] = at(side * arm.reach, 0);
            for (int k = post.foot + post.height - arm.down - kInsulator; k > y + 5; --k) {
                w.set_if_air(x, k, z, w.id("iron_chain[axis=y]"));
            }
            w.set(x, y + 1, z, w.id("smooth_stone"));
            for (int k = 2; k <= 4; ++k) {
                w.set(x, y + k, z, w.id("brown_terracotta"));
            }
            w.set(x, y + 5, z, w.id("iron_block"));
        }
    }
}

void pole(World& w, const Post& post) {
    foot(w, post.x, post.foot, post.z, w.id("spruce_log[axis=y]"));
    for (int y = 1; y <= post.height; ++y) {
        w.set(post.x, post.foot + y, post.z, w.id(y < 3 ? "spruce_log[axis=y]" : "spruce_fence"));
    }
    for (const int side : {-1, 1}) {
        w.set(post.x + side * post.arm_x, post.foot + post.height - 1, post.z + side * post.arm_z, w.id("spruce_fence"));
        w.set(post.x + side * post.arm_x, post.foot + post.height, post.z + side * post.arm_z, w.id("flower_pot"));  // stands in for a china insulator
    }
}

}  // namespace

void build_line(World& w, const Line& line) {
    const auto near = [&](const Post& a, const Post& b) {
        constexpr int kMargin = 12;
        return std::max(a.x, b.x) >= w.x0() - kMargin && std::min(a.x, b.x) < w.x0() + region_size + kMargin && std::max(a.z, b.z) >= w.z0() - kMargin &&
               std::min(a.z, b.z) < w.z0() + region_size + kMargin;
    };
    for (const Post& post : line.posts) {
        if (!near(post, post)) {
            continue;
        }
        switch (post.kind) {
            case PostKind::pylon:
            case PostKind::corner: pylon(w, post); break;
            case PostKind::outlet: substation(w, post, false); break;
            case PostKind::substation: substation(w, post, true); break;
            case PostKind::pole: pole(w, post); break;
        }
    }
    for (std::size_t i = 1; i < line.posts.size(); ++i) {
        const Post& a = line.posts[i - 1];
        const Post& b = line.posts[i];
        if (!near(a, b)) {
            continue;
        }
        const double span = std::hypot(a.x - b.x, a.z - b.z);
        const int ay = a.foot + a.height, by = b.foot + b.height;
        if (a.kind == PostKind::pole) {
            for (const int side : {-1, 1}) {
                wire(w, {a.x + side * a.arm_x, ay + 1, a.z + side * a.arm_z}, {b.x + side * b.arm_x, by + 1, b.z + side * b.arm_z}, 1.6);
            }
            continue;
        }
        wire(w, {a.x, ay + 1, a.z}, {b.x, by + 1, b.z}, sag_of(span) * 0.7);
        for (const Arm& arm : kArms) {
            for (const int side : {-1, 1}) {
                const int o = side * arm.reach, down = arm.down + kInsulator;
                wire(w, {a.x + o * a.arm_x, ay - down, a.z + o * a.arm_z}, {b.x + o * b.arm_x, by - down, b.z + o * b.arm_z}, sag_of(span));
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------------- masts, water

namespace {

void cabin(World& w, int x0, int y, int z0, int x1, int z1, std::string_view colour) {
    for (int x = x0; x <= x1; ++x) {
        for (int z = z0; z <= z1; ++z) {
            foot(w, x, y, z, w.id("smooth_stone"));
            for (int h = 1; h <= 3; ++h) {
                w.set(x, y + h, z, w.id(h == 3 ? "light_gray_concrete" : colour));
            }
            w.set(x, y + 4, z, w.id("smooth_stone_slab[type=bottom]"));
        }
    }
    w.set(x0, y + 2, (z0 + z1) / 2, w.id("light_gray_glazed_terracotta[facing=west]"));  // louvres
}

void radio_mast(World& w, int x, int y, int z, int high) {
    const BlockId red = w.id("red_concrete"), white = w.id("white_concrete"), bars = w.id("iron_bars"), lamp = w.id("shroomlight");
    for (int a = -2; a <= 2; ++a) {
        for (int b = -2; b <= 2; ++b) {
            foot(w, x + a, y, z + b, w.id("smooth_stone"));
        }
    }
    for (int k = 1; k <= high; ++k) {
        const BlockId paint = k / 8 % 2 == 0 ? red : white;
        const bool slim = k > high - 14;
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                const bool corner = a != 0 && b != 0;
                if (slim ? a == 0 && b == 0 : corner) {
                    w.set(x + a, y + k, z + b, paint);
                } else if (!slim && !(a == 0 && b == 0) && (k % 4 == 0 || (k % 4 == 2) == (a == 0))) {
                    w.set(x + a, y + k, z + b, bars);
                }
            }
        }
    }
    w.set(x, y + high + 1, z, lamp);
    w.set(x, y + high - 14, z, white);
    for (const int k : {high / 3, high * 2 / 3}) {
        w.set(x, y + k, z, lamp);
        for (const Dir d : all_dirs) {
            // Guy ropes to anchors in the ground.
            const int ax = x + dx(d) * 15, az = z + dz(d) * 15;
            int ay = y + 12;
            while (ay > bottom_y && w.get(ax, ay, az) == air) {
                --ay;
            }
            wire(w, {x + 2 * dx(d), y + k, z + 2 * dz(d)}, {ax, ay + 1, az}, 0);
            w.set(ax, ay, az, w.id("smooth_stone"));
            w.set(ax, ay + 1, az, w.id("polished_andesite"));
        }
    }
    // Dishes that look out over the land.
    for (const auto& [k, d] : {std::pair{high / 2, Dir::east}, std::pair{high / 2 + 5, Dir::south}, std::pair{high / 2 - 6, Dir::west}}) {
        for (int a = -1; a <= 1; ++a) {
            for (int b = -1; b <= 1; ++b) {
                w.set(x + dx(d) * 3 + dz(d) * a, y + k + b, z + dz(d) * 3 + dx(d) * a, w.id("smooth_quartz"));
            }
        }
        w.set(x + dx(d) * 2, y + k, z + dz(d) * 2, w.id("light_gray_concrete"));
        w.set(x + dx(d) * 4, y + k, z + dz(d) * 4, bars);
    }
    cabin(w, x + 4, y, z - 1, x + 7, z + 2, "white_concrete");
}

void phone_mast(World& w, int x, int y, int z, int high) {
    for (int a = -3; a <= 3; ++a) {
        for (int b = -3; b <= 3; ++b) {
            foot(w, x + a, y, z + b, w.id("smooth_stone"));
            const bool edge = std::abs(a) == 3 || std::abs(b) == 3;
            for (int k = 1; k <= 4; ++k) {
                w.set(x + a, y + k, z + b, edge && k <= 2 && !(b == 3 && a == 0) ? w.id("iron_bars") : air);
            }
        }
    }
    for (int k = 1; k <= high; ++k) {
        w.set(x, y + k, z, w.id(k < high / 2 ? "light_gray_concrete" : "andesite_wall"));
    }
    for (const int k : {high - 3, high - 9}) {
        for (const Dir d : all_dirs) {
            w.set(x + dx(d), y + k, z + dz(d), w.id("iron_bars"));
            for (int h = -1; h <= 1; ++h) {
                w.set(x + 2 * dx(d), y + k + h, z + 2 * dz(d), w.id("white_concrete"));
            }
        }
        w.set(x, y + k, z, w.id("light_gray_concrete"));
    }
    w.set(x, y + high + 1, z, w.id("waxed_lightning_rod[facing=up,powered=false,waterlogged=false]"));
    w.set(x + 2, y + 1, z - 2, w.id("light_gray_concrete"));
    w.set(x + 2, y + 2, z - 2, w.id("light_gray_concrete"));
    w.set(x + 1, y + 1, z - 2, w.id("green_concrete"));
}

}  // namespace

void build_masts(World& world, const Atlas& atlas, const FreeLand& land) {
    const int rx = world.x0() / region_size, rz = world.z0() / region_size;
    constexpr int kStep = 8, kMargin = 24;
    // The best hill: high, and higher than the land round it.
    struct Hill {
        double score;
        int x, z;
    };
    std::vector<Hill> hills;
    for (int z = kMargin; z < region_size - kMargin; z += kStep) {
        for (int x = kMargin; x < region_size - kMargin; x += kStep) {
            const double here = atlas.ground(world.x0() + x, world.z0() + z);
            double around = 0;
            for (const auto& [a, b] : {std::pair{-44, 0}, std::pair{44, 0}, std::pair{0, -44}, std::pair{0, 44}}) {
                around += atlas.ground(world.x0() + x + a, world.z0() + z + b) / 4;
            }
            if (here - around > 5) {
                hills.push_back({here + 1.5 * (here - around), world.x0() + x, world.z0() + z});
            }
        }
    }
    std::ranges::stable_sort(hills, std::greater{}, &Hill::score);
    for (const Hill& hill : hills) {
        if (land.is_free(hill.x, hill.z, 9, 9)) {
            const int y = land.top(hill.x, hill.z), high = std::min(62, top_y - 6 - y);
            if (high > 30) {
                radio_mast(world, hill.x, y, hill.z, high);
                land.take(hill.x, hill.z, 9);
            }
            break;
        }
    }
    // Phones must work beside the freeway.
    Rng rng(hash_at(stream_seed(atlas.seed(), "phone masts"), rx, 0, rz));
    for (const auto& road : atlas.roads(rx, rz)) {
        if (road->kind != RoadKind::freeway) {
            continue;
        }
        const double at = rng.range(0.2, 0.8);
        const int side = rng.chance(0.5) ? 1 : -1;
        for (int attempt = 0; attempt < 12; ++attempt) {
            const auto i = static_cast<std::size_t>(clamp01(at + attempt * 0.03 * (attempt % 2 == 0 ? 1 : -1)) * static_cast<double>(road->points.size() - 1));
            const RoadPoint& p = road->points[i];
            const double off = side * (half_width_of(RoadKind::freeway) + 13 + attempt * 2);
            const int x = static_cast<int>(p.x - p.along_z * off), z = static_cast<int>(p.z + p.along_x * off);
            if (land.is_free(x, z, 5, 4)) {
                phone_mast(world, x, land.top(x, z), z, rng.pick(25, 32));
                land.take(x, z, 5);
                break;
            }
        }
    }
}

void build_water_tower(World& w, const Atlas& atlas, const FreeLand& land) {
    const int rx = w.x0() / region_size, rz = w.z0() / region_size;
    const auto village = atlas.village(rx, rz);
    Rng rng(hash_at(stream_seed(atlas.seed(), "water towers"), rx, 0, rz));
    if (!village || rng.chance(0.2)) {
        return;
    }
    const double begin = rng.range(0, 6.28);
    for (int attempt = 0; attempt < 48; ++attempt) {
        const double a = begin + attempt * 0.785, away = 52 + attempt / 8 * 13;
        const int x = static_cast<int>(village->x + std::cos(a) * away), z = static_cast<int>(village->z + std::sin(a) * away);
        if (!land.is_free(x, z, 7, 5)) {
            continue;
        }
        land.take(x, z, 7);
        const int y = land.top(x, z), high = std::min(rng.pick(19, 25), top_y - 16 - y);
        const bool old = rng.chance(0.5);
        const Works s(Frame(w, x, y, z, Dir::south), 1, 1, 0);
        const Mix brick = s.brick, stone = w.mix({{"stone_bricks", 4}, {"andesite", 1}});
        const std::string_view paint = rng.chance(0.5) ? "light_blue_concrete" : "white_concrete";
        for (int u = -4; u <= 4; ++u) {
            for (int v = -4; v <= 4; ++v) {
                if (std::hypot(u, v) < 4.6) {
                    foot(w, x + u, y, z + v, w.id("stone_bricks"));
                }
            }
        }
        if (old) {
            // A brick shaft that swells into the tank, with a slate cone.
            for (int k = 1; k <= high; ++k) {
                s.ring(0, 0, lerp(3.6, 2.9, static_cast<double>(k) / high), k, k, k <= 2 ? stone : k % 7 == 0 ? Mix(w.id("smooth_sandstone")) : brick);
            }
            for (const Side side : all_sides) {
                for (int k = 5; k < high - 2; k += 7) {
                    const int r = static_cast<int>(lerp(3.6, 2.9, static_cast<double>(k) / high));
                    s.box(du(side) * r, k, dv(side) * r, du(side) * r, k + 1, dv(side) * r, "light_blue_stained_glass");
                }
            }
        } else {
            // Steel legs that lean in, a riser in the middle, and rings of braces.
            for (int k = 1; k <= high; ++k) {
                const double r = lerp(4.4, 3.2, static_cast<double>(k) / high);
                for (int i = 0; i < 6; ++i) {
                    const double angle = i * 1.0472;
                    s.set(static_cast<int>(std::lround(r * std::cos(angle))), k, static_cast<int>(std::lround(r * std::sin(angle))), "light_gray_concrete");
                }
                if (k % 7 == 0) {
                    for (int u = -4; u <= 4; ++u) {
                        for (int v = -4; v <= 4; ++v) {
                            if (std::abs(std::hypot(u, v) - r) < 0.7) {
                                s.set_if_air(u, k, v, "iron_bars");
                            }
                        }
                    }
                }
                s.set(0, k, 0, "white_concrete");
            }
        }
        const Mix skin = old ? brick : Mix(w.id(paint));
        const std::string_view roof = old ? "polished_deepslate" : "smooth_quartz";
        constexpr int kTank = 7;
        s.disc(0, 0, 4.3, high + 1, old ? stone : Mix(w.id("light_gray_concrete")));
        for (int k = 2; k <= kTank; ++k) {
            const bool ends = k == 2 || k == kTank;
            s.disc(0, 0, ends ? 4.7 : 5.2, high + k, ends ? Mix(w.id(old ? "smooth_sandstone" : "light_gray_concrete")) : skin);
            if (!ends) {
                s.disc(0, 0, 4, high + k, Mix(w.id("water[level=0]")));
            }
        }
        s.disc(0, 0, 7.3, high + 2, old ? stone : Mix(w.id("light_gray_concrete")));
        s.ring(0, 0, 7.3, high + 3, high + 3, Mix(w.id("iron_bars")));
        for (int step = 0; step < 6; ++step) {
            s.disc(0, 0, 5.6 - step, high + kTank + 1 + (old ? step : step / 2), Mix(w.id(std::string(roof) + (old || step % 2 == 1 ? "_slab[type=double]" : "_slab[type=bottom]"))));
        }
        s.set(0, high + kTank + (old ? 7 : 4), 0, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        // The ladder, on a rail of its own, comes up through the gallery's floor. The tank's wall must stay whole.
        for (int k = 1; k <= high + 2; ++k) {
            s.set(0, k, -5, old ? "stone_bricks" : "light_gray_concrete");
            s.set(0, k, -6, s.facing("ladder", Side::front));
        }
        return;
    }
}

}  // namespace industry
