#include "life/walkways.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "life/places.hpp"

namespace {

constexpr double kStretch = 8;
constexpr double kEndReach = 5;  // from the end of one street, another this near can be entered

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

}  // namespace

const std::vector<Stretch>& Walkways::stretches(RegionKey region) const {
    static const std::vector<Stretch> none;
    const auto found = stretches_.find(region);
    return found == stretches_.end() ? none : found->second;
}

int Walkways::add(Walkway way) {
    const int id = static_cast<int>(walkways_.size());
    if (way.junction < 0) {
        for (double s = 0; s + kStretch <= way.path.length(); s += kStretch) {
            const Stretch stretch{id, s, s + kStretch, way.path.at(s + kStretch / 2).at};
            stretches_[region_of(stretch.middle.x, stretch.middle.z)].push_back(stretch);
        }
    }
    walkways_.push_back(std::move(way));
    return id;
}

void Walkways::add_region(RegionKey region) {
    if (!regions_.insert(region).second) {
        return;
    }
    const auto site = network_.atlas().city(region.first, region.second);
    if (Network::is_old_town(region)) {
        add_old_town();
    } else if (site) {
        add_pavements(region, *site);
    }
    add_country(region);
}

// Round every block between the streets, and across the streets at each corner.
void Walkways::add_pavements(RegionKey region, const CitySite& site) {
    using namespace streets;
    const double x0 = region.first * region_size + centre, z0 = region.second * region_size + centre, y = site.ground + 1;
    // The four corners of each crossing, by side of the crossing: west or east, north or south.
    struct Corner {
        Spot at;
        std::vector<std::pair<int, bool>> ways;  // a walkway, and whether it starts here
    };
    std::vector<Corner> corners(static_cast<std::size_t>(count * count * 4));
    const auto corner = [&](int i, int k, bool east, bool south) -> Corner& {
        return corners[static_cast<std::size_t>(((i * count + k) * 2 + (east ? 1 : 0)) * 2 + (south ? 1 : 0))];
    };
    const metro::StreetPlan plan = metro::street_plan(network_.atlas(), site);
    const std::vector<metro::Crossing> crossings = metro::crossings(plan);
    const auto kind_at = [&](int i, int k) { return crossings[static_cast<std::size_t>(i * count + k)].kind; };
    std::map<std::pair<int, int>, int> junction_at;
    for (const int id : network_.junctions_in(region)) {
        const Junction& j = network_.junctions()[static_cast<std::size_t>(id)];
        if (j.signals) {
            junction_at[{static_cast<int>(std::lround(j.at.x - x0)), static_cast<int>(std::lround(j.at.z - z0))}] = id;
        }
    }
    for (int i = 0; i < count; ++i) {
        for (int k = 0; k < count; ++k) {
            // Round a roundabout the pavement lies further out.
            constexpr double kOutside = 8;
            const bool ring = kind_at(i, k) == metro::Meeting::roundabout;
            const double ox = ring ? kOutside : pavement_corner(is_boulevard(line(i))), oz = ring ? kOutside : pavement_corner(is_boulevard(line(k)));
            for (const bool east : {false, true}) {
                for (const bool south : {false, true}) {
                    corner(i, k, east, south).at = {x0 + line(i) + (east ? ox : -ox), y, z0 + line(k) + (south ? oz : -oz)};
                }
            }
        }
    }
    const auto connect = [&](Corner& a, Corner& b, Walkway way) {
        const int id = add(std::move(way));
        a.ways.emplace_back(id, true);
        b.ways.emplace_back(id, false);
    };
    // Straight from one place to the next, a point for every block.
    const auto walk_to = [](Path& path, const Spot& to) {
        const Spot from = path.points.back();
        const int pieces = std::max(1, static_cast<int>(distance(from, to)));
        for (int n = 1; n <= pieces; ++n) {
            const double t = static_cast<double>(n) / pieces;
            path.add({lerp(from.x, to.x, t), to.y, lerp(from.z, to.z, t)});
        }
    };
    // Along a street, on one side of it: 1 for the side of the larger coordinate, -1 for the other.
    const auto along = [&](Corner& a, Corner& b, int street, bool north_south, double sign) {
        constexpr double kPastRing = 12.5;
        const bool wide = is_boulevard(line(street));
        const double across = (north_south ? x0 : z0) + line(street) + sign * pavement(wide);
        Walkway way;
        way.path.add(a.at);
        const auto beyond = [&](const Corner& c, double towards) {
            // A corner that lies beside the pavement's line belongs to a roundabout.
            const double here = north_south ? c.at.z : c.at.x, off = std::abs((north_south ? c.at.x : c.at.z) - across);
            const double at = here + towards * (off > 1 ? kPastRing - 8 : 0);
            return north_south ? Spot{across, y, at} : Spot{at, y, across};
        };
        walk_to(way.path, beyond(a, 1));
        walk_to(way.path, beyond(b, -1));
        walk_to(way.path, b.at);
        connect(a, b, std::move(way));
    };
    const auto whole = [](metro::Piece p) { return p == metro::Piece::street || metro::is_one_way(p); };
    for (int i = 0; i < count; ++i) {
        for (int k = 0; k < count; ++k) {
            for (const bool far_side : {false, true}) {
                if (k + 1 < count && whole(plan.north_south_pieces[static_cast<std::size_t>(i)][static_cast<std::size_t>(k + 1)])) {
                    along(corner(i, k, far_side, true), corner(i, k + 1, far_side, false), i, true, far_side ? 1 : -1);
                }
                if (i + 1 < count && whole(plan.east_west_pieces[static_cast<std::size_t>(k)][static_cast<std::size_t>(i + 1)])) {
                    along(corner(i, k, true, far_side), corner(i + 1, k, false, far_side), k, false, far_side ? 1 : -1);
                }
                // From one corner to the next: over the arm between them, or along the pavement where there is none.
                const auto cross = [&](Corner& a, Corner& b, Dir side, bool crosses_north_south) {
                    const bool arm = crossings[static_cast<std::size_t>(i * count + k)].arms[static_cast<std::size_t>(side)];
                    if (arm && kind_at(i, k) != metro::Meeting::signals) {
                        return;  // no one crosses where no signals stop the traffic
                    }
                    Walkway way;
                    if (arm) {
                        way.junction = junction_at.at({line(i), line(k)});
                        way.crosses_north_south = crosses_north_south;
                    }
                    way.path.add(a.at);
                    walk_to(way.path, b.at);
                    connect(a, b, std::move(way));
                };
                cross(corner(i, k, false, far_side), corner(i, k, true, far_side), far_side ? Dir::south : Dir::north, true);
                cross(corner(i, k, far_side, false), corner(i, k, far_side, true), far_side ? Dir::east : Dir::west, false);
            }
        }
    }
    // Along the avenue that bends through a park, on both sides.
    for (const metro::Run& run : metro::runs(plan)) {
        if (run.middle.size() < 3) {
            continue;
        }
        Path middle;
        for (const metro::StreetPoint& p : run.middle) {
            middle.add({p.x, y, p.z});
        }
        const auto ends = [&](int crossing, bool east, bool south) -> Corner& { return corner(crossing / count, crossing % count, east, south); };
        for (const bool east : {false, true}) {
            // It runs south, so its right is west.
            const double right = pavement(false) * (east ? -1 : 1);
            Corner &a = ends(run.from, east, true), &b = ends(run.to, east, false);
            Walkway way;
            way.path.add(a.at);
            for (double s = 1; s < middle.length(); s += 1) {
                const Pose p = middle.at(s);
                walk_to(way.path, {p.at.x - p.along_z * right, y, p.at.z + p.along_x * right});
            }
            walk_to(way.path, b.at);
            connect(a, b, std::move(way));
        }
    }
    for (const Corner& c : corners) {
        for (const auto& [way, starts] : c.ways) {
            auto& links = starts ? walkways_[static_cast<std::size_t>(way)].from_start : walkways_[static_cast<std::size_t>(way)].from_end;
            for (const auto& [other, other_starts] : c.ways) {
                if (other != way) {
                    links.push_back({other, other_starts ? 0 : walkways_[static_cast<std::size_t>(other)].path.length()});
                }
            }
        }
    }
}

void Walkways::add_old_town() {
    const std::size_t first = walkways_.size();
    for (const Road& road : network_.capital().roads) {
        // On the wide roads, to one side of the carts.
        const double side = road.use == Use::main_road ? -(road.width / 2.0 - 1.1) : 0;
        Walkway way;
        way.setting = Setting::old_town;
        const auto finish = [&] {
            if (way.path.points.size() > 4) {
                add(way);
            }
            way.path = {};
        };
        for (std::size_t i = 0; i < road.samples.size(); i += 2) {
            const RoadSample& s = road.samples[i];
            if (old_town::in_market(s.x, s.z)) {
                finish();
            } else {
                way.path.add({s.x - s.along_z * side, step_height(s.height), s.z + s.along_x * side});
            }
        }
        finish();
    }
    link_ends(first);
}

void Walkways::add_country(RegionKey region) {
    const std::size_t first = walkways_.size();
    const double x0 = region.first * region_size, z0 = region.second * region_size;
    for (const auto& road : network_.roads(region)) {
        if (road->kind != RoadKind::path && road->kind != RoadKind::paved) {
            continue;
        }
        const double side = road->kind == RoadKind::path ? 0 : country::paved_verge;
        Walkway way;
        way.setting = Setting::country;
        const auto finish = [&] {
            if (way.path.points.size() > 12) {
                add(way);
            }
            way.path = {};
        };
        // Each region has its own piece, so none is made twice.
        for (const RoadPoint& p : road->points) {
            if (p.x >= x0 && p.x < x0 + region_size && p.z >= z0 && p.z < z0 + region_size) {
                way.path.add({p.x - p.along_z * side, step_height(p.height), p.z + p.along_x * side});
            } else {
                finish();
            }
        }
        finish();
    }
    link_ends(first);
}

// Streets start and end beside others without sharing a point, so look for the nearest place on each.
void Walkways::link_ends(std::size_t first) {
    for (std::size_t i = first; i < walkways_.size(); ++i) {
        for (const bool start : {true, false}) {
            const Spot end = start ? walkways_[i].path.points.front() : walkways_[i].path.points.back();
            auto& links = start ? walkways_[i].from_start : walkways_[i].from_end;
            for (std::size_t other = first; other < walkways_.size(); ++other) {
                if (other == i) {
                    continue;
                }
                const Path& path = walkways_[other].path;
                double best = kEndReach, at = -1;
                for (std::size_t n = 0; n < path.points.size(); ++n) {
                    if (const double away = distance(path.points[n], end); away < best && std::abs(path.points[n].y - end.y) < 1.6) {
                        best = away;
                        at = path.travelled[n];
                    }
                }
                if (at >= 0) {
                    links.push_back({static_cast<int>(other), at});
                }
            }
        }
    }
}
