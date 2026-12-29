#include "life/walkways.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "life/places.hpp"
#include "life/real_walks.hpp"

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
    if (!way.crossing) {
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
    if (network_.is_real()) {
        add_real(region);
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
    std::map<std::pair<int, int>, int> junction_at;
    for (const int id : network_.junctions_in(region)) {
        const Junction& j = network_.junctions()[static_cast<std::size_t>(id)];
        if (j.signals) {
            junction_at[{static_cast<int>(std::lround(j.at.x - x0)), static_cast<int>(std::lround(j.at.z - z0))}] = id;
        }
    }
    for (int i = 0; i < count; ++i) {
        for (int k = 0; k < count; ++k) {
            const double ox = pavement_corner(is_boulevard(line(i))), oz = pavement_corner(is_boulevard(line(k)));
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
    // Along a street, on one side of it; near a boulevard's corners one walks further out than along it.
    const auto along = [&](Corner& a, Corner& b, bool boulevard, bool north_south, double sign) {
        Walkway way;
        way.path.add(a.at);
        const double shift = sign * (pavement(boulevard) - pavement_corner(boulevard));
        const double length = distance(a.at, b.at);
        const double dx = (b.at.x - a.at.x) / length, dz = (b.at.z - a.at.z) / length;
        const auto point = [&](double s, double side) { return Spot{a.at.x + dx * s + (north_south ? side : 0), y, a.at.z + dz * s + (north_south ? 0 : side)}; };
        for (double s = 1; s < length; s += 1) {
            way.path.add(point(s, shift * std::min(clamp01((s - 3) / 4), clamp01((length - 3 - s) / 4))));
        }
        way.path.add(b.at);
        connect(a, b, std::move(way));
    };
    for (int i = 0; i < count; ++i) {
        for (int k = 0; k < count; ++k) {
            for (const bool far_side : {false, true}) {
                if (k + 1 < count) {
                    along(corner(i, k, far_side, true), corner(i, k + 1, far_side, false), is_boulevard(line(i)), true, far_side ? 1 : -1);
                }
                if (i + 1 < count) {
                    along(corner(i, k, true, far_side), corner(i + 1, k, false, far_side), is_boulevard(line(k)), false, far_side ? 1 : -1);
                }
                const int junction = junction_at.at({line(i), line(k)});
                const auto zebra = [&](Corner& a, Corner& b, bool crosses_north_south) {
                    Walkway way;
                    way.junction = junction;
                    way.crossing = true;
                    way.crosses_north_south = crosses_north_south;
                    const int pieces = static_cast<int>(distance(a.at, b.at));
                    for (int n = 0; n <= pieces; ++n) {
                        const double t = static_cast<double>(n) / pieces;
                        way.path.add({lerp(a.at.x, b.at.x, t), y, lerp(a.at.z, b.at.z, t)});
                    }
                    connect(a, b, std::move(way));
                };
                zebra(corner(i, k, false, far_side), corner(i, k, true, far_side), true);
                zebra(corner(i, k, far_side, false), corner(i, k, far_side, true), false);
            }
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

void Walkways::add_real(RegionKey region) {
    const WalkPlan* plan = network_.walks(region);
    if (plan == nullptr) {
        return;
    }
    const std::size_t first = walkways_.size();
    const auto length = [&](int id) { return walkways_[static_cast<std::size_t>(id)].path.length(); };
    for (const WalkPlan::Piece& piece : plan->pieces) {
        Walkway way;
        way.path = piece.path;
        way.density = piece.density;
        way.narrow = piece.narrow;
        way.over_tracks = piece.over_tracks;
        if (piece.crossing) {
            way.crossing = true;
            way.signals_at = piece.crossing->signals;
            way.crosses_north_south = piece.crossing->crosses_north_south;
        }
        for (const auto& [from, to] : {std::pair{&piece.from_start, &way.from_start}, {&piece.from_end, &way.from_end}}) {
            for (const WalkPlan::Link& link : *from) {
                to->push_back({static_cast<int>(first) + link.piece, link.at});
            }
        }
        add(std::move(way));
    }
    // At the border the ends of two regions' pieces lie beside each other.
    constexpr double kBeside = 2.2;
    const auto by_the_border = [](const Spot& p) {
        const auto near = [](double v) {
            const double in = v - std::floor(v / region_size) * region_size;
            return in < kBeside || in > region_size - kBeside;
        };
        return near(p.x) || near(p.z);
    };
    for (std::size_t i = first; i < walkways_.size(); ++i) {
        for (const bool start : {true, false}) {
            const Spot end = start ? walkways_[i].path.points.front() : walkways_[i].path.points.back();
            if (!by_the_border(end) || walkways_[i].crossing) {
                continue;
            }
            for (std::size_t k = 0; k < first; ++k) {
                Walkway& other = walkways_[k];
                for (const bool its_start : {true, false}) {
                    const Spot& there = its_start ? other.path.points.front() : other.path.points.back();
                    if (!other.crossing && distance(there, end) < kBeside && std::abs(there.y - end.y) < 1.1) {
                        (start ? walkways_[i].from_start : walkways_[i].from_end).push_back({static_cast<int>(k), its_start ? 0 : length(static_cast<int>(k))});
                        (its_start ? other.from_start : other.from_end).push_back({static_cast<int>(i), start ? 0 : length(static_cast<int>(i))});
                    }
                }
            }
        }
    }
    for (std::size_t i = first; i < walkways_.size(); ++i) {
        for (const bool start : {true, false}) {
            for (const Walkway::Link& link : start ? walkways_[i].from_start : walkways_[i].from_end) {
                if (link.at > 1 && link.at < length(link.walkway) - 1) {
                    walkways_[static_cast<std::size_t>(link.walkway)].branches.push_back({link.at, {static_cast<int>(i), start ? 0 : length(static_cast<int>(i))}});
                }
            }
        }
    }
    for (Walkway& way : walkways_) {
        if (way.junction >= 0 || !way.signals_at) {
            continue;
        }
        for (const int id : network_.junctions_in(region_of(way.signals_at->x, way.signals_at->z))) {
            const Junction& j = network_.junctions()[static_cast<std::size_t>(id)];
            if (j.signals && distance(j.at, *way.signals_at) < 0.01) {
                way.junction = id;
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

std::optional<Spot> Walkways::waiting_place(int way, double along, int direction, double aside, int before_them) const {
    constexpr double kEach = 0.5, kClear = 1.27 + 0.45 + 0.05;  // half a bus, and the room that Traffic leaves beside people
    constexpr int kFarthestBack = 16;
    const Walkway& w = walkways_[static_cast<std::size_t>(way)];
    const auto place = [&](int back) {
        const Pose p = w.path.at(std::clamp(along - direction * back * kEach, 0.0, w.path.length()));
        const double out = w.narrow ? 0 : aside * direction;
        return Spot{p.at.x - p.along_z * out, p.at.y, p.at.z + p.along_x * out};
    };
    const auto clear = [&](const Spot& at) {
        const auto& stretches = network_.stretches(region_of(at.x, at.z));
        return std::ranges::none_of(stretches, [&](const Stretch& s) {
            if (std::hypot(s.middle.x - at.x, s.middle.z - at.z) > 14) {
                return false;
            }
            const Path& lane = network_.lanes()[static_cast<std::size_t>(s.lane)].path;
            for (double t = s.from; t <= s.to; t += 0.5) {
                const Spot p = lane.at(t).at;
                if (std::abs(p.y - at.y) < 2.5 && std::hypot(p.x - at.x, p.z - at.z) < kClear) {
                    return true;
                }
            }
            return false;
        });
    };
    const auto is_off_tracks = [&](int back) {
        const double at = std::clamp(along - direction * back * kEach, 0.0, w.path.length());
        return std::ranges::none_of(w.over_tracks, [&](const auto& tracks) { return at > tracks.first && at < tracks.second; });
    };
    // The kerb is full of posts, so they wait one behind the other. If a track runs behind them, they stand closer together.
    for (int back = before_them; back >= 0; --back) {
        if (const Spot at = place(back); is_off_tracks(back) && clear(at)) {
            return at;
        }
    }
    for (int back = before_them + 1; back <= kFarthestBack && back * kEach <= (direction > 0 ? along : w.path.length() - along); ++back) {
        if (const Spot at = place(back); is_off_tracks(back) && clear(at)) {
            return at;
        }
    }
    return std::nullopt;
}
