// What holds the points of a soft body together, and what the wind does to its skin. Here goes nearly all the time that it costs, so eight are done at once.
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

#include "engine/rigid/soft/must.hpp"
#include "engine/rigid/soft/soft_body.hpp"

namespace engine::rigid {

namespace {

constexpr float kPlate = 1.2f;        // how much a flat thing holds up the wind, as a part of the wind's own pressure
constexpr float kShortest = 1e-9f;    // metres: what is shorter points nowhere

// Makes the rows: `points_of(i)` are those of thing i, and `fill(row, lane, i)` writes down the rest of it.
template <typename Row, std::size_t kPoints, typename PointsOf, typename Fill>
std::vector<Row> laid(std::size_t things, std::size_t points, const PointsOf& points_of, const Fill& fill) {
    std::vector<std::array<std::uint32_t, kPoints>> all;
    all.reserve(things);
    for (std::size_t i = 0; i < things; ++i) {
        all.push_back(points_of(i));
    }
    std::vector<Row> rows;
    for (const Which& which : rows_of_eight<kPoints>(all, points)) {
        Row& row = rows.emplace_back();
        for (std::size_t lane = 0; lane < kLanes; ++lane) {
            for (std::size_t k = 0; k < kPoints; ++k) {
                row.points[k][lane] = all[which[lane]][k];
            }
            fill(row, lane, which[lane]);
        }
    }
    return rows;
}

}  // namespace

void SoftBody::lay_ties() {
    const std::size_t count = plan_.points.size();
    must(std::ranges::all_of(plan_.ties, [&](const SoftPlan::Tie& t) { return t.one < count && t.two < count && t.one != t.two && t.gives >= 0; }), "a tie of a soft body has a wrong end");
    ties_ = laid<Ties, 2>(plan_.ties.size(), count, [&](std::size_t i) { return std::array{plan_.ties[i].one, plan_.ties[i].two}; }, [&](Ties& row, std::size_t lane, std::size_t i) {
        const SoftPlan::Tie& t = plan_.ties[i];
        const float far = length(plan_.points[t.two] - plan_.points[t.one]);
        row.length.of[lane] = far, row.from.of[lane] = t.pulls ? std::max(far, kShortest) : kShortest, row.gives.of[lane] = t.gives;
    });
    must(std::ranges::all_of(plan_.bends, [&](const SoftPlan::Bend& b) { return b.one < count && b.middle < count && b.two < count && b.gives > 0; }), "a bend of a soft body has a wrong point");
    bends_ = laid<Bends, 3>(plan_.bends.size(), count, [&](std::size_t i) { return std::array{plan_.bends[i].one, plan_.bends[i].middle, plan_.bends[i].two}; },
                            [&](Bends& row, std::size_t lane, std::size_t i) { row.gives.of[lane] = plan_.bends[i].gives; });
    faces_ = laid<Faces, 3>(plan_.skin.size() / 3, count, [&](std::size_t i) { return std::array{plan_.skin[3 * i], plan_.skin[3 * i + 1], plan_.skin[3 * i + 2]}; }, [](Faces&, std::size_t, std::size_t) {});
}

// The pieces, and their brakes. The shape and the volume of a piece are two numbers, and both hardly change while it is squashed flat and grows wide. Its
// six edges notice whatever it does, and so they brake. As stiff as springs along them would be that together make the same material: of all directions a
// fifth lies along any one.
void SoftBody::lay_pieces() {
    const std::size_t count = plan_.points.size();
    std::vector<Mat3> edges;
    for (const std::array<std::uint32_t, 4>& corner : plan_.pieces) {
        must(std::ranges::all_of(corner, [&](std::uint32_t p) { return p < count; }), "a piece of a soft body has a wrong corner");
        const auto& p = plan_.points;
        edges.push_back({{p[corner[1]] - p[corner[0]], p[corner[2]] - p[corner[0]], p[corner[3]] - p[corner[0]]}});
        must(determinant(edges.back()) > 0, "a piece of a soft body is flat or inside out");
    }
    pieces_ = laid<Pieces, 4>(edges.size(), count, [&](std::size_t i) { return plan_.pieces[i]; }, [&](Pieces& row, std::size_t lane, std::size_t i) {
        const Mat3 back = inverse(edges[i]);
        for (std::size_t k = 0; k < 3; ++k) {
            row.back.row[k].x.of[lane] = back.row[k].x, row.back.row[k].y.of[lane] = back.row[k].y, row.back.row[k].z.of[lane] = back.row[k].z;
        }
        const float volume = determinant(edges[i]) / 6;
        row.shape_gives.of[lane] = 1 / (shear_ * volume), row.volume_gives.of[lane] = 1 / (bulk_ * volume);
    });
    std::map<std::pair<std::uint32_t, std::uint32_t>, float> stiff;
    for (std::size_t n = 0; n < edges.size(); ++n) {
        const float volume = determinant(edges[n]) / 6;
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t k = i + 1; k < 4; ++k) {
                stiff[std::minmax(plan_.pieces[n][i], plan_.pieces[n][k])] += plan_.stiff * volume * 5 / 6;
            }
        }
    }
    const std::vector<std::pair<std::pair<std::uint32_t, std::uint32_t>, float>> brakes(stiff.begin(), stiff.end());
    brakes_ = laid<Ties, 2>(brakes.size(), count, [&](std::size_t i) { return std::array{brakes[i].first.first, brakes[i].first.second}; }, [&](Ties& row, std::size_t lane, std::size_t i) {
        const auto& [ends, hard] = brakes[i];
        const float far = length(plan_.points[ends.second] - plan_.points[ends.first]);
        row.length.of[lane] = far, row.from.of[lane] = kShortest, row.gives.of[lane] = far * far / hard;
    });
}

// There and back by turns, or what comes first would always give way most.
void SoftBody::hold_together(float seconds, bool forwards, bool braking) {
    const auto each = [&](const auto& all, const auto& action) {
        for (std::size_t i = 0; i < all.size(); ++i) {
            action(all[forwards ? i : all.size() - 1 - i]);
        }
    };
    if (braking) {
        each(brakes_, [&](const Ties& t) { solve(t, seconds, true); });
    } else {
        each(pieces_, [&](const Pieces& p) { solve(p, seconds); });
    }
    each(bends_, [&](const Bends& b) { solve(b, seconds, braking); });
    each(ties_, [&](const Ties& t) { solve(t, seconds, braking); });
}

// Each triangle holds up the wind with the part of it that meets it squarely. Reckoned so that it can stop the air, but never throws it back.
void SoftBody::blow(Vec3 wind, float seconds) {
    if (plan_.air <= 0) {
        return;
    }
    const Eight one = all_eight(1), third = all_eight(1.0f / 3), two = all_eight(2), three = all_eight(3), nine = all_eight(9), thick = all_eight(0.5f * plan_.air * kPlate), time = all_eight(seconds);
    const Eight3 blows{all_eight(wind.x), all_eight(wind.y), all_eight(wind.z)};
    for (const Faces& face : faces_) {
        const auto& p = face.points;
        const Eight3 a = taken(at_, p[0]), across = cross(taken(at_, p[1]) - a, taken(at_, p[2]) - a);
        const Eight twice = length(across);
        const Eight3 out = across * (one / twice);
        std::array<Eight3, 3> speed{};
        std::array<Eight, 3> per_kilo{};
        for (std::size_t k = 0; k < 3; ++k) {
            speed[k] = taken(speed_, p[k]), per_kilo[k] = taken(per_kilo_, p[k]);
        }
        const Eight meets = dot(blows - (speed[0] + speed[1] + speed[2]) * third, out), hard = absolute(meets);
        const Eight push = thick * hard * twice / two * time, light = (per_kilo[0] + per_kilo[1] + per_kilo[2]) / nine;
        const Eight by = meets * push / (one + push * light) / three;
        for (std::size_t k = 0; k < 3; ++k) {
            give_back(either(twice.of <= 0, speed[k], speed[k] + out * (by * per_kilo[k])), speed_, p[k]);
        }
    }
}

// Moves the points along `ways`, by which `wrong` grows, until it is as small as what `gives` leaves of it (XPBD). Braking: the same for their speeds. It
// is done apart from the rest, because what is braked and pulled at once looks softer than it is. `which`: the lanes in which anything is to be done.
template <std::size_t kPoints>
[[gnu::always_inline]] inline void SoftBody::settle(const std::array<Which, kPoints>& points, const std::array<Eight3, kPoints>& ways, const Eight& wrong, const Eight& gives, const Eight::Truths& which, float seconds, bool braking) {
    std::vector<Vec3>& what = braking ? speed_ : at_;
    std::array<Eight, kPoints> per_kilo;
    Eight light{};
    for (std::size_t i = 0; i < kPoints; ++i) {
        per_kilo[i] = taken(per_kilo_, points[i]);
        light = light + per_kilo[i] * dot(ways[i], ways[i]);
    }
    Eight by{};
    if (braking) {
        for (std::size_t i = 0; i < kPoints; ++i) {
            by = by - dot(ways[i], taken(speed_, points[i]));
        }
        by = by / (light + gives / all_eight(plan_.brakes * seconds));
    } else {
        by = Eight{-wrong.of} / (light + gives / all_eight(seconds * seconds));
    }
    const Eight::Truths moves = which & ~(light.of <= 0);
    for (std::size_t i = 0; i < kPoints; ++i) {
        const Eight3 now = taken(what, points[i]);
        give_back(either(moves, now + ways[i] * (by * per_kilo[i]), now), what, points[i]);
    }
}

void SoftBody::solve(const Ties& ties, float seconds, bool braking) {
    const Eight3 way = taken(at_, ties.points[1]) - taken(at_, ties.points[0]);
    const Eight now = length(way);
    const Eight3 along = way * (all_eight(1) / now);
    settle<2>(ties.points, {along * all_eight(-1), along}, now - ties.length, ties.gives, now.of > ties.from.of, seconds, braking);
}

void SoftBody::solve(const Bends& bends, float seconds, bool braking) {
    const Eight3 off = taken(at_, bends.points[0]) - taken(at_, bends.points[1]) * all_eight(2) + taken(at_, bends.points[2]);
    const Eight now = length(off);
    const Eight3 way = off * (all_eight(1) / now);
    settle<3>(bends.points, {way, way * all_eight(-2), way}, now, bends.gives, now.of > kShortest, seconds, braking);
}

void SoftBody::solve(const Pieces& pieces, float seconds) {
    const auto bent = [&] {
        const Eight3 a = taken(at_, pieces.points[0]);
        return pieces.back * Eight33{{taken(at_, pieces.points[1]) - a, taken(at_, pieces.points[2]) - a, taken(at_, pieces.points[3]) - a}};  // where the axes have gone
    };
    const auto pull = [&](const Eight33& by_axis, const Eight& wrong, const Eight& gives, const Eight::Truths& which) {
        const Eight33 ways = flipped(pieces.back) * by_axis;
        settle<4>(pieces.points, {(ways.row[0] + ways.row[1] + ways.row[2]) * all_eight(-1), ways.row[0], ways.row[1], ways.row[2]}, wrong, gives, which, seconds, false);
    };
    // First its shape, then its volume.
    const Eight33 f = bent();
    const Eight size = root(dot(f.row[0], f.row[0]) + dot(f.row[1], f.row[1]) + dot(f.row[2], f.row[2])), by = all_eight(1) / size;
    pull({{f.row[0] * by, f.row[1] * by, f.row[2] * by}}, size, pieces.shape_gives, size.of > kShortest);
    const Eight33 g = bent();
    pull({{cross(g.row[1], g.row[2]), cross(g.row[2], g.row[0]), cross(g.row[0], g.row[1])}}, determinant(g) - all_eight(1) - all_eight(shear_ / bulk_), pieces.volume_gives, Eight::Truths{} == 0);
}

}  // namespace engine::rigid
