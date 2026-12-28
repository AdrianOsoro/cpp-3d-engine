#include "real/shape.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <numbers>

namespace real::built {

namespace {

constexpr double kSlack = 0.7;                                  // surveyed walls wobble by less than this
constexpr double kCorner = 24 * std::numbers::pi / 180;         // a sharper turn starts a new face
constexpr double kSlightCorner = 9 * std::numbers::pi / 180;    // the same between two long walls
constexpr double kLongWall = 7;

double to_segment(Metres a, Metres b, double x, double z, double* along = nullptr) {
    const double dx = b.x - a.x, dz = b.z - a.z, length = dx * dx + dz * dz;
    const double t = length > 0 ? std::clamp(((x - a.x) * dx + (z - a.z) * dz) / length, 0.0, 1.0) : 0;
    if (along != nullptr) {
        *along = t * std::sqrt(length);
    }
    return std::hypot(x - a.x - t * dx, z - a.z - t * dz);
}

void thin(const Line& in, std::size_t a, std::size_t b, std::vector<bool>& keep) {
    double most = kSlack;
    std::size_t far = 0;
    for (std::size_t i = a + 1; i < b; ++i) {
        const double off = to_segment(in[a], in[b % in.size()], in[i].x, in[i].z);
        if (off > most) {
            most = off;
            far = i;
        }
    }
    if (far != 0) {
        keep[far] = true;
        thin(in, a, far, keep);
        thin(in, far, b, keep);
    }
}

// The ring without its small steps, starting at a true corner.
Line plain_ring(const Line& ring) {
    if (ring.size() < 4) {
        return ring;
    }
    std::size_t start = 0, other = 0;
    double most = 0;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const double away = ring[i].x * 0.87 + ring[i].z * 0.5;
        if (i == 0 || away > most) {
            most = away;
            start = i;
        }
    }
    Line turned(ring.begin() + static_cast<std::ptrdiff_t>(start), ring.end());
    turned.insert(turned.end(), ring.begin(), ring.begin() + static_cast<std::ptrdiff_t>(start));
    most = -1;
    for (std::size_t i = 1; i < turned.size(); ++i) {
        const double away = std::hypot(turned[i].x - turned[0].x, turned[i].z - turned[0].z);
        if (away > most) {
            most = away;
            other = i;
        }
    }
    std::vector<bool> keep(turned.size(), false);
    keep[0] = keep[other] = true;
    thin(turned, 0, other, keep);
    thin(turned, other, turned.size(), keep);
    Line out;
    for (std::size_t i = 0; i < turned.size(); ++i) {
        if (keep[i]) {
            out.push_back(turned[i]);
        }
    }
    return out.size() < 3 ? turned : out;
}

double signed_area(const Line& ring) {
    double sum = 0;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Metres a = ring[i], b = ring[(i + 1) % ring.size()];
        sum += a.x * b.z - b.x * a.z;
    }
    return sum / 2;
}

struct Side {
    Metres a, b;
    double start = 0;  // along the ring
    double nx = 0, nz = 0;
    int face = 0;
};

// Splits a ring into sides that know their face.
std::vector<Side> sides_of(const Line& raw, bool hole, std::vector<Face>& faces) {
    const Line ring = plain_ring(raw);
    const std::size_t n = ring.size();
    const double turn = (signed_area(ring) > 0 ? 1 : -1) * (hole ? -1 : 1);
    std::vector<Side> sides;
    double along = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const Metres a = ring[i], b = ring[(i + 1) % n];
        const double length = std::hypot(b.x - a.x, b.z - a.z);
        if (length < 1e-6) {
            continue;
        }
        sides.push_back({a, b, along, turn * (b.z - a.z) / length, -turn * (b.x - a.x) / length, 0});
        along += length;
    }
    const auto length_of = [](const Side& s) { return std::hypot(s.b.x - s.a.x, s.b.z - s.a.z); };
    double longest = 0;
    for (std::size_t i = 0; i < sides.size(); ++i) {
        bool fresh = i == 0;
        if (i > 0) {
            const Side &p = sides[i - 1], &q = sides[i];
            const double bend = std::abs(std::atan2(p.nx * q.nz - p.nz * q.nx, p.nx * q.nx + p.nz * q.nz));
            fresh = bend > kCorner || (bend > kSlightCorner && length_of(p) > kLongWall && length_of(q) > kLongWall);
            if (!fresh && bend > kSlightCorner / 2) {
                faces.back().curved = true;
            }
        }
        if (fresh) {
            faces.push_back({0, 0, 0, hole, false});
            longest = 0;
        }
        sides[i].face = static_cast<int>(faces.size()) - 1;
        if (length_of(sides[i]) > longest) {
            longest = length_of(sides[i]);
            faces.back().nx = sides[i].nx;
            faces.back().nz = sides[i].nz;
        }
    }
    return sides;
}

}  // namespace

double distance_to(const Line& ring, double x, double z) {
    double best = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < ring.size(); ++i) {
        best = std::min(best, to_segment(ring[i], ring[(i + 1) % ring.size()], x, z));
    }
    return best;
}

bool holds(const Outline& outline, double x, double z) {
    bool in = false;
    const auto count = [&](const Line& ring) {
        for (std::size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
            const Metres a = ring[i], b = ring[j];
            if ((a.z > z) != (b.z > z) && x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x) {
                in = !in;
            }
        }
    };
    count(outline.outer);
    for (const Line& hole : outline.holes) {
        count(hole);
    }
    return in;
}

Shape shape_of(const Outline& outline) {
    Shape s;
    if (outline.outer.size() < 3) {
        return s;
    }
    double lx = outline.outer[0].x, hx = lx, lz = outline.outer[0].z, hz = lz;
    for (const Metres p : outline.outer) {
        lx = std::min(lx, p.x), hx = std::max(hx, p.x), lz = std::min(lz, p.z), hz = std::max(hz, p.z);
    }
    s.x0 = static_cast<int>(std::floor(lx)) - 1;
    s.z0 = static_cast<int>(std::floor(lz)) - 1;
    s.w = static_cast<int>(std::ceil(hx)) + 1 - s.x0;
    s.d = static_cast<int>(std::ceil(hz)) + 1 - s.z0;
    const std::size_t total = static_cast<std::size_t>(s.w) * static_cast<std::size_t>(s.d);
    s.cells.assign(total, Cell::outside);
    s.spot_of.assign(total, -1);
    s.depth.assign(total, 0);

    std::vector<double> cuts;
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        cuts.clear();
        const double at = z + 0.5;
        const auto cut = [&](const Line& ring) {
            for (std::size_t i = 0; i < ring.size(); ++i) {
                const Metres a = ring[i], b = ring[(i + 1) % ring.size()];
                if ((a.z > at) != (b.z > at)) {
                    cuts.push_back((b.x - a.x) * (at - a.z) / (b.z - a.z) + a.x);
                }
            }
        };
        cut(outline.outer);
        for (const Line& hole : outline.holes) {
            cut(hole);
        }
        std::ranges::sort(cuts);
        for (std::size_t i = 0; i + 1 < cuts.size(); i += 2) {
            for (int x = static_cast<int>(std::ceil(cuts[i] - 0.5)); x + 0.5 < cuts[i + 1]; ++x) {
                if (s.in_box(x, z)) {
                    s.cells[s.at(x, z)] = Cell::inner;
                }
            }
        }
    }

    std::vector<Side> sides = sides_of(outline.outer, false, s.faces);
    for (const Line& hole : outline.holes) {
        if (hole.size() >= 3) {
            const std::vector<Side> more = sides_of(hole, true, s.faces);
            sides.insert(sides.end(), more.begin(), more.end());
        }
    }

    struct Placed {
        WallSpot spot;
        double along;
    };
    std::vector<Placed> placed;
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            if (s.cells[s.at(x, z)] == Cell::outside) {
                continue;
            }
            ++s.area;
            const bool edge = s.cell(x - 1, z) == Cell::outside || s.cell(x + 1, z) == Cell::outside || s.cell(x, z - 1) == Cell::outside || s.cell(x, z + 1) == Cell::outside;
            if (!edge) {
                continue;
            }
            double best = std::numeric_limits<double>::max(), along = 0;
            const Side* nearest = nullptr;
            for (const Side& side : sides) {
                double t = 0;
                const double off = to_segment(side.a, side.b, x + 0.5, z + 0.5, &t);
                if (off < best - 1e-9) {
                    best = off;
                    along = side.start + t;
                    nearest = &side;
                }
            }
            WallSpot spot{x, z, nearest->face, 0, Dir::north, nearest->nx, nearest->nz};
            double most = -2;
            for (const Dir dir : all_dirs) {
                if (s.cell(x + dx(dir), z + dz(dir)) == Cell::outside) {
                    const double fits = dx(dir) * nearest->nx + dz(dir) * nearest->nz;
                    if (fits > most) {
                        most = fits;
                        spot.out = dir;
                    }
                }
            }
            placed.push_back({spot, along});
        }
    }
    std::ranges::sort(placed, [](const Placed& a, const Placed& b) {
        if (a.spot.face != b.spot.face) {
            return a.spot.face < b.spot.face;
        }
        if (a.along != b.along) {
            return a.along < b.along;
        }
        return a.spot.z != b.spot.z ? a.spot.z < b.spot.z : a.spot.x < b.spot.x;
    });
    std::deque<std::pair<int, int>> queue;
    for (Placed& p : placed) {
        p.spot.i = s.faces[static_cast<std::size_t>(p.spot.face)].count++;
        s.cells[s.at(p.spot.x, p.spot.z)] = Cell::wall;
        s.spot_of[s.at(p.spot.x, p.spot.z)] = static_cast<int>(s.walls.size());
        s.depth[s.at(p.spot.x, p.spot.z)] = 1;
        s.walls.push_back(p.spot);
        queue.emplace_back(p.spot.x, p.spot.z);
    }
    while (!queue.empty()) {
        const auto [x, z] = queue.front();
        queue.pop_front();
        const int next = std::min(255, s.deep(x, z) + 1);
        for (const Dir dir : all_dirs) {
            const int nx = x + dx(dir), nz = z + dz(dir);
            if (s.inner(nx, nz) && s.depth[s.at(nx, nz)] == 0) {
                s.depth[s.at(nx, nz)] = static_cast<std::uint8_t>(next);
                queue.emplace_back(nx, nz);
            }
        }
    }
    return s;
}

Frame frame_of(const Outline& outline) {
    // The direction that most of the wall's length follows; corners are mostly square, so quarter turns count as equal.
    const Line ring = plain_ring(outline.outer);
    double c = 0, s = 0;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const double x = ring[(i + 1) % ring.size()].x - ring[i].x, z = ring[(i + 1) % ring.size()].z - ring[i].z, length = std::hypot(x, z), a = 4 * std::atan2(z, x);
        c += length * length * std::cos(a);
        s += length * length * std::sin(a);
    }
    const double angle = std::atan2(s, c) / 4;
    Frame f{0, 0, std::cos(angle), std::sin(angle), 0, 0};
    double lu = 1e18, hu = -1e18, lv = 1e18, hv = -1e18;
    for (const Metres p : ring) {
        lu = std::min(lu, f.u(p.x, p.z)), hu = std::max(hu, f.u(p.x, p.z)), lv = std::min(lv, f.v(p.x, p.z)), hv = std::max(hv, f.v(p.x, p.z));
    }
    const Metres middle{f.x((lu + hu) / 2, (lv + hv) / 2), f.z((lu + hu) / 2, (lv + hv) / 2)};
    f.cx = middle.x, f.cz = middle.z;
    f.half_u = (hu - lu) / 2, f.half_v = (hv - lv) / 2;
    if (f.half_v > f.half_u) {
        std::swap(f.half_u, f.half_v);
        const double ux = f.ux;
        f.ux = -f.uz, f.uz = ux;
    }
    return f;
}

}  // namespace real::built
