// Roofs over any outline: flat ones with parapets and machines, and sloping ones laid in half blocks as a surface over the
// columns, so that they close at any angle.
#include <algorithm>
#include <cmath>
#include <limits>

#include "real/site.hpp"

namespace real::built {

namespace {

bool is_flat(RoofKind kind) { return kind == RoofKind::flat || kind == RoofKind::unknown; }

double deepest(const Job& job) {
    double most = 0;
    for (const std::uint8_t d : job.shape.depth) {
        most = std::max(most, static_cast<double>(d));
    }
    return most;
}

void flat_roof(Job& job) {
    const Shape& s = job.shape;
    const Look& l = job.look;
    const int deck = job.deck(), top = job.high;
    const BlockId lamp = job.id("sea_lantern"), cover = job.id(l.roof == "gray_concrete" ? "gray_carpet" : l.roof.contains("red") ? "red_carpet" : "light_gray_carpet");
    const BlockId surface = job.id(l.roof), edge = job.id(l.cornice ? l.trim : l.style == Style::terrace || l.style == Style::victorian || l.style == Style::civic ? l.wall.front().first : l.roof), machine = job.id("light_gray_concrete"), grille = job.id("gray_concrete");
    for (const WallSpot& w : s.walls) {
        if (job.mine(w.x, w.z) && job.starts_at(w.x, w.z) < deck && l.parapet) {
            job.world.set(w.x, job.base + deck + 1, w.z, edge);
        }
    }
    // The rooms for lifts and machines stand back from the edge and are what the map calls the top.
    const double depth = deepest(job);
    const int back = std::max(3, static_cast<int>(depth * 0.45));
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            if (!s.inner(x, z) || !job.mine(x, z) || job.starts_at(x, z) >= deck) {
                continue;
            }
            if (job.world.get(x, job.base + deck, z) == lamp) {  // in the ceiling of a low top storey
                job.world.set(x, job.base + deck + 1, z, cover);
            } else {
                job.world.set(x, job.base + deck, z, surface);
            }
            const int in = s.deep(x, z);
            constexpr int kDeepEnough = 4, kUnitsAlong = 9, kUnitsAcross = 7;
            if (s.area > 200 && in >= kDeepEnough && (l.plant == 0 || in < back - 1) && !l.cornice && l.style != Style::station && l.style != Style::church && l.style != Style::civic && l.style != Style::terrace) {
                // Coolers stand in straight rows, some places left out.
                const int u = static_cast<int>(std::floor(job.axis.u(x, z))), v = static_cast<int>(std::floor(job.axis.v(x, z)));
                const int a = ((u % kUnitsAlong) + kUnitsAlong) % kUnitsAlong, b = ((v % kUnitsAcross) + kUnitsAcross) % kUnitsAcross;
                if (a < 3 && b < 2 && hash_at(job.seed, (u - a) / kUnitsAlong, 11, (v - b) / kUnitsAcross) % 12 == 0) {
                    job.world.set(x, job.base + deck + 1, z, a == 1 ? grille : machine);
                }
            }
            if (l.plant > 0 && in >= back) {
                for (int h = deck + 1; h <= top; ++h) {
                    const bool side = in == back;
                    job.world.set(x, job.base + h, z, h == top ? machine : side ? ((h - deck) % 2 == 0 ? grille : machine) : air);
                }
            }
        }
    }
    if (l.pediment && job.front >= 0) {
        // The middle of the parapet rises, as it did over nearly every shop and terrace of the 1880s.
        const int count = s.faces[static_cast<std::size_t>(job.front)].count, half = std::max(1, std::min(count, 14) / 5);
        for (const WallSpot& w : s.walls) {
            if (w.face == job.front && job.mine(w.x, w.z) && job.starts_at(w.x, w.z) < deck) {
                const int off = std::abs(2 * w.i - count + 1) / 2;
                if (off <= half) {
                    job.world.set(w.x, job.base + deck + 2, w.z, off <= half / 2 ? edge : job.id(slab(l.trim_family)));
                } else if (w.i == 0 || w.i == count - 1) {
                    job.world.set(w.x, job.base + deck + 2, w.z, job.id(slab(l.trim_family)));
                }
            }
        }
    }
}

}  // namespace

int eaves_of(const Job& job) {
    const Look& l = job.look;
    if (is_flat(l.roof_kind)) {
        return std::max(2, job.high - (l.parapet ? 1 : 0) - l.plant);
    }
    const double depth = deepest(job);
    const double slope = l.style == Style::church ? 1.3 : l.style == Style::big_box ? 0.2 : 0.55;
    const int low = l.style == Style::shed ? 2 : 3;
    return std::max(low, job.high - std::max(1, static_cast<int>(std::lround(depth * slope))));
}

void build_roof(Job& job) {
    if (is_flat(job.look.roof_kind)) {
        flat_roof(job);
        return;
    }
    const Shape& s = job.shape;
    const Look& l = job.look;
    const int deck = job.deck(), rise = std::max(1, job.high - deck);
    const Frame f = frame_of(job.b.outline);
    RoofKind kind = l.roof_kind;
    if ((kind == RoofKind::gabled || kind == RoofKind::skillion || kind == RoofKind::round) && s.area < 0.78 * 4 * f.half_u * f.half_v) {
        kind = RoofKind::hipped;  // over an L or a T only equal slopes from every wall meet
    }
    const auto from_wall = [&](int x, int z) {
        double off = distance_to(job.b.outline.outer, x + 0.5, z + 0.5);
        for (const Line& hole : job.b.outline.holes) {
            off = std::min(off, distance_to(hole, x + 0.5, z + 0.5));
        }
        return off;
    };
    // Only the depth is worth measuring exactly on small roofs; large ones make do with counted steps.
    const bool exact = s.area < 3000;
    std::vector<int> halves(s.cells.size(), -1);
    double most = 0.5;
    std::vector<double> deep(s.cells.size(), 0);
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            if (s.cell(x, z) == Cell::outside) {
                continue;
            }
            const double u = f.u(x + 0.5, z + 0.5), v = f.v(x + 0.5, z + 0.5);
            double t = 0;
            switch (kind) {
                case RoofKind::gabled: t = f.half_v - std::abs(v); break;
                case RoofKind::skillion: t = f.half_v + v; break;
                case RoofKind::round: t = std::sqrt(std::max(0.0, f.half_v * f.half_v - v * v)); break;
                case RoofKind::dome: t = std::sqrt(std::max(0.0, 1 - (u * u) / (f.half_u * f.half_u) - (v * v) / (f.half_v * f.half_v))); break;
                default: t = exact ? from_wall(x, z) : s.deep(x, z) - 0.5; break;
            }
            deep[s.at(x, z)] = std::max(0.0, t);
            most = std::max(most, t);
        }
    }
    for (std::size_t i = 0; i < halves.size(); ++i) {
        if (s.cells[i] != Cell::outside) {
            halves[i] = std::max(1, static_cast<int>(std::lround(deep[i] / most * 2 * rise)));
        }
    }
    const BlockId full = job.id(l.roof), half = job.id(l.roof_slab + "[type=bottom,waterlogged=false]"), under = job.id(l.roof_slab + "[type=top,waterlogged=false]"), wall = job.id(l.wall.front().first);
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            const std::size_t at = s.at(x, z);
            if (s.cells[at] == Cell::outside) {
                continue;
            }
            int lowest = halves[at];
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                if (s.cell(nx, nz) != Cell::outside) {
                    lowest = std::min(lowest, halves[s.at(nx, nz)]);
                } else {
                    job.jut(nx, deck, nz, under);  // the eaves
                }
            }
            if (!job.mine(x, z) || job.starts_at(x, z) >= deck) {
                continue;
            }
            const int whole = halves[at] / 2;
            for (int h = 1; h <= whole; ++h) {
                const bool shell = h >= lowest / 2;
                job.world.set(x, job.base + deck + h, z, shell ? full : s.cells[at] == Cell::wall ? wall : air);
            }
            if (halves[at] % 2 != 0) {
                job.world.set(x, job.base + deck + whole + 1, z, half);
            }
        }
    }
    const bool home = l.style == Style::weatherboard || l.style == Style::brick_house;
    if (home && hash_at(job.seed, 1, 2, 3) % 3 != 0) {
        // A chimney where the roof is about half as high as it gets.
        std::size_t best = SIZE_MAX;
        for (std::size_t i = 0; i < halves.size(); ++i) {
            if (s.cells[i] == Cell::inner && halves[i] >= rise && (best == SIZE_MAX || hash_at(job.seed, static_cast<int>(i), 0, 0) < hash_at(job.seed, static_cast<int>(best), 0, 0))) {
                best = i;
            }
        }
        if (best != SIZE_MAX) {
            const int x = s.x0 + static_cast<int>(best % static_cast<std::size_t>(s.w)), z = s.z0 + static_cast<int>(best / static_cast<std::size_t>(s.w));
            for (int h = deck + 1; h <= job.high + 1 && job.mine(x, z); ++h) {
                job.world.set(x, job.base + h, z, job.id("bricks"));
            }
        }
    }
}

}  // namespace real::built
