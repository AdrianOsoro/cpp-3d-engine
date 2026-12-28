#include "interior/fitter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace interior {

namespace {

constexpr int kSeen = 3;  // walls are looked at up to this height

Dir sideways(Dir in, bool mirrored) { return turn(in, mirrored ? -1 : 1); }

}  // namespace

BlockId Wording::block(const char* text, const Taste& taste, Dir in, bool mirrored) {
    const std::uint64_t what = taste.key * 8 + static_cast<std::uint64_t>(in) * 2 + (mirrored ? 1 : 0) + 1;
    const std::uint64_t slot = mix_bits(reinterpret_cast<std::uintptr_t>(text) ^ what * 0x9e3779b9u) % table_.size();
    Known& known = table_[slot];
    if (known.text == text && known.what == what) {
        return known.id;
    }
    std::string state;
    for (const char* c = text; *c != '\0'; ++c) {
        if (*c != '$') {
            state += *c;
            continue;
        }
        switch (*++c) {
            case 'w': state += taste.wood; break;
            case 'v': state += taste.dark; break;
            case 'c': state += taste.cloth; break;
            case 'd': state += taste.cloth2; break;
            case 'k': state += taste.counter; break;
            case 'K': state += taste.counter_block; break;
            case 't': state += taste.lamp; break;
            case 'L': state += taste.light; break;
            case 'p': state += taste.partition; break;
            case 'f': state += taste.wet_floor; break;
            case 'i': state += name_of(in); break;
            case 'o': state += name_of(opposite(in)); break;
            case 'r': state += name_of(sideways(in, mirrored)); break;
            case 'l': state += name_of(opposite(sideways(in, mirrored))); break;
            case 'a': state += in == Dir::north || in == Dir::south ? 'x' : 'z'; break;  // axis along the wall
            default: break;
        }
    }
    // Bamboo is not a wood like the others: it has no logs.
    known = {text, what, world_->id(state)};
    return known.id;
}

Fitter::Fitter(Blocks& blocks, Wording& wording, const Room& room, const Taste& taste, std::uint64_t seed)
    : blocks_(blocks), words_(wording), room_(room), taste_(taste), rng_(seed), wide_(std::min(room.x1 - room.x0 + 1, Cells::most)), deep_(std::min(room.z1 - room.z0 + 1, Cells::most)),
      sides_(static_cast<std::size_t>(std::max(0, wide_) * std::max(0, deep_) * 4)) {
    for (int j = 0; j < deep_; ++j) {
        for (int i = 0; i < wide_; ++i) {
            if (room.shape == nullptr || room.shape->has(i, j)) {
                cells_.add(i, j);
                // Whatever stands here already stays.
                const Matter low = matter(i, j, 1), high = matter(i, j, 2);
                if ((low != Matter::air && low != Matter::passable) || (high != Matter::air && high != Matter::passable) || matter(i, j, 0) == Matter::air) {
                    taken_.add(i, j);
                }
            }
        }
    }
    area_ = cells_.count();
    look_round();
    for (const Vec3& at : room.keep_clear) {
        if (cells_.has(at.x - room.x0, at.z - room.z0) && !taken_.has(at.x - room.x0, at.z - room.z0)) {
            keep_.add(at.x - room.x0, at.z - room.z0);
        }
    }
}

void Fitter::look_round() {
    cells_.each([&](int i, int j) {
        for (const Dir d : all_dirs) {
            const int ni = i + dx(d), nj = j + dz(d);
            Side s;
            if (!cells_.has(ni, nj)) {
                for (int h = 1; h <= std::min(kSeen, tall()); ++h) {
                    const Matter m = matter(ni, nj, h);
                    s.glass = static_cast<std::uint8_t>(s.glass | (m == Matter::glass ? 1 << h : 0));
                    s.solid = static_cast<std::uint8_t>(s.solid | (m == Matter::solid ? 1 << h : 0));
                }
                const Matter low = matter(ni, nj, 1), high = matter(ni, nj, 2);
                const bool through = (low == Matter::air || low == Matter::passable) && (high == Matter::air || high == Matter::passable) && matter(ni, nj, 0) != Matter::air;
                s.kind = low == Matter::door ? Edge::door : through ? Edge::gap : s.glass != 0 ? Edge::glass : Edge::wall;
                windows_ += s.kind == Edge::glass ? 1 : 0;
            }
            sides_[static_cast<std::size_t>((j * wide_ + i) * 4 + static_cast<int>(d))] = s;
            if (s.kind == Edge::door || s.kind == Edge::gap) {
                keep_.add(i, j);
                doors_.push_back({i, j, d});
                // One more step in, so that nobody bumps into the first piece.
                const int bi = i - dx(d), bj = j - dz(d);
                if (area_ >= 14 && cells_.has(bi, bj) && !taken_.has(bi, bj)) {
                    keep_.add(bi, bj);
                }
            }
        }
    });
    keep_ = keep_.without(taken_);
}

std::pair<int, int> Fitter::cell(const Place& p, int a, int b) const {
    const Dir right = sideways(p.in, p.mirrored), out = opposite(p.in);
    return {p.i + dx(right) * a + dx(out) * b, p.j + dz(right) * a + dz(out) * b};
}

double Fitter::from_door(int i, int j) const {
    double nearest = 99;
    for (const Doorway& d : doors_) {
        nearest = std::min(nearest, std::hypot(d.i - i, d.j - j));
    }
    return nearest;
}

double Fitter::glass_near(const Place& place, int wide) const {
    int glass = 0;
    for (int a = 0; a < wide; ++a) {
        const auto [i, j] = cell(place, a, 0);
        glass += cells_.has(i, j) && side(i, j, place.in).kind == Edge::glass ? 1 : 0;
    }
    return glass;
}

std::optional<double> Fitter::judge(const Piece& piece, const Place& place, const Wish& wish) const {
    double score = 0;
    for (const Part& part : piece.parts) {
        const auto [i, j] = cell(place, part.a, part.b);
        const bool may_skip = (part.flags & (kSoft | kMaybe)) != 0;
        if (!cells_.has(i, j) || taken_.has(i, j)) {
            if (may_skip) {
                continue;
            }
            return std::nullopt;
        }
        if (may_skip) {
            continue;
        }
        if (part.h > tall() || at(i, j, part.h) != air || ((part.flags & kHigh) == 0 && keep_.has(i, j))) {
            return std::nullopt;
        }
        if (part.b == 0 && wish.where != Wish::middle) {
            const Side& behind = side(i, j, place.in);
            if (behind.kind == Edge::door || behind.kind == Edge::gap) {
                return std::nullopt;
            }
            const int bit = 1 << std::min(part.h, kSeen);
            if ((part.flags & kBacked) != 0 && (behind.solid & bit) == 0) {
                return std::nullopt;
            }
            if ((behind.glass & bit) != 0) {
                if (part.h >= 2 && (part.flags & kSmall) == 0) {
                    return std::nullopt;  // it would block the window
                }
                score -= wish.glass * 0.5;
            }
            if (part.h == 1 && behind.kind == Edge::glass) {
                score -= wish.glass;
            }
        }
        // Tall things do not stand in other windows either, at the ends of a row.
        if (part.h >= 2 && (part.flags & (kSmall | kHigh)) == 0) {
            for (const Dir d : all_dirs) {
                const Side& beside = side(i, j, d);
                if (d != place.in && (beside.glass & (1 << std::min(part.h, kSeen))) != 0) {
                    score -= 1.5;
                }
            }
        }
    }
    int reached = 0;
    for (const auto& [a, b] : piece.reach) {
        const auto [i, j] = cell(place, a, b);
        reached += cells_.has(i, j) && !taken_.has(i, j) ? 1 : 0;
    }
    if (!piece.reach.empty() && (piece.reach_any ? reached == 0 : reached < static_cast<int>(piece.reach.size()))) {
        return std::nullopt;
    }
    if (wish.where == Wish::wall) {
        // Ends against another wall or another piece look tidy; a gap of one cell does not.
        for (const int end : {-1, piece.wide}) {
            const auto [i, j] = cell(place, end, 0);
            const auto [i2, j2] = cell(place, end < 0 ? -2 : piece.wide + 1, 0);
            const bool free = cells_.has(i, j) && !taken_.has(i, j), free2 = cells_.has(i2, j2) && !taken_.has(i2, j2);
            score += !free ? 0.6 : !free2 ? -0.7 : 0;
        }
    }
    if (wish.bonus) {
        score += wish.bonus(place);
    }
    return score;
}

bool Fitter::stays_open(const Piece& piece, const Place& place) const {
    Cells taken = taken_, wanted = keep_;
    for (const Part& part : piece.parts) {
        const auto [i, j] = cell(place, part.a, part.b);
        if ((part.flags & (kSoft | kHigh)) == 0 && part.h <= 2 && cells_.has(i, j)) {
            if ((part.flags & kMaybe) != 0 && keep_.has(i, j)) {
                continue;
            }
            taken.add(i, j);
        }
    }
    const Cells free = cells_.without(taken);
    bool any = false;
    for (const auto& [a, b] : piece.reach) {
        const auto [i, j] = cell(place, a, b);
        any = any || free.has(i, j);
        if (!piece.reach_any) {
            wanted.add(i, j);
        }
    }
    if (!piece.reach.empty() && !any) {
        return false;
    }
    if (free.none()) {
        return false;
    }
    const Cells seen = flood(first_of(wanted.none() ? free : wanted), free);
    // All of it, with no pocket cut off behind the furniture.
    return seen == free && wanted.without(seen).none();
}

void Fitter::build(const Piece& piece, const Place& place) {
    for (const Part& part : piece.parts) {
        const auto [i, j] = cell(place, part.a, part.b);
        if (!cells_.has(i, j) || part.h > tall()) {
            continue;
        }
        if ((part.flags & kSoft) != 0) {
            if (!taken_.has(i, j) && at(i, j, part.h) == air) {
                set(i, j, part.h, block(part.state, place));
            }
            continue;
        }
        const Matter here = matter(i, j, part.h);
        if (here != Matter::air && here != Matter::passable) {
            continue;
        }
        if ((part.flags & kMaybe) != 0) {
            const Side& behind = side(i, j, place.in);
            const int bit = 1 << std::min(part.h, kSeen);
            if (((part.flags & kHigh) == 0 && (keep_.has(i, j) || (part.h == 1 && taken_.has(i, j)))) || ((part.flags & kBacked) != 0 && (part.b != 0 || (behind.solid & bit) == 0)) ||
                (part.b == 0 && part.h >= 2 && (part.flags & kSmall) == 0 && (behind.glass & bit) != 0)) {
                continue;
            }
            // What stands on something needs it to be there.
            if (part.h >= 2 && (part.flags & kHigh) == 0 && at(i, j, part.h - 1) == air) {
                continue;
            }
        }
        set(i, j, part.h, block(part.state, place));
        if ((part.flags & kHigh) == 0 && part.h <= 2) {
            taken_.add(i, j);
        }
    }
    for (const auto& [a, b] : piece.reach) {
        const auto [i, j] = cell(place, a, b);
        if (cells_.has(i, j) && !taken_.has(i, j) && !piece.reach_any) {
            keep_.add(i, j);
        }
    }
    ++pieces_;
}

bool Fitter::put_at(const Piece& piece, const Place& place) {
    if (!judge(piece, place, {.where = Wish::middle}) || !stays_open(piece, place)) {
        return false;
    }
    build(piece, place);
    return true;
}

std::optional<Place> Fitter::put(const Piece& piece, const Wish& wish) {
    struct Candidate {
        double score;
        Place place;
    };
    std::vector<Candidate> found;
    const std::uint64_t salt = rng_.bits();
    const double mid_i = (wide_ - 1) / 2.0, mid_j = (deep_ - 1) / 2.0;
    cells_.without(taken_).each([&](int i, int j) {
        for (const Dir in : all_dirs) {
            if (wish.where != Wish::middle && side(i, j, in).kind == Edge::inside) {
                continue;
            }
            for (const bool mirrored : {false, true}) {
                const Place place{i, j, in, mirrored};
                if (wish.where == Wish::corner) {
                    const Dir left = opposite(sideways(in, mirrored));
                    const Edge beside = side(i, j, left).kind;
                    if (beside != Edge::wall && beside != Edge::glass) {
                        continue;
                    }
                }
                std::optional<double> score = judge(piece, place, wish);
                if (!score) {
                    continue;
                }
                if (wish.where == Wish::middle) {
                    int far = 0;
                    for (const Part& part : piece.parts) {
                        far = std::max(far, part.b);
                    }
                    const auto [a, b] = cell(place, 0, 0);
                    const auto [c, d] = cell(place, piece.wide - 1, far);
                    // Free all round, as far as possible.
                    for (int end = -1; end <= piece.wide; ++end) {
                        for (int b2 = -1; b2 <= far + 1; ++b2) {
                            if (end < 0 || b2 < 0 || end == piece.wide || b2 > far) {
                                const auto [bi, bj] = cell(place, end, b2);
                                *score -= taken_.has(bi, bj) ? 0.5 : 0;
                            }
                        }
                    }
                    *score -= std::hypot((a + c) / 2.0 - mid_i, (b + d) / 2.0 - mid_j) * 0.5;
                }
                *score += 0.5 * unit_at(salt, i, static_cast<int>(in) * 2 + (mirrored ? 1 : 0), j);
                found.push_back({*score, place});
            }
        }
    });
    // Few are looked at before one fits, so taking the best again and again beats sorting them all.
    constexpr int kTries = 24;
    for (int n = 0; n < kTries && !found.empty(); ++n) {
        const auto best = std::ranges::max_element(found, {}, &Candidate::score);
        if (stays_open(piece, best->place)) {
            const Place place = best->place;
            build(piece, place);
            return place;
        }
        *best = found.back();
        found.pop_back();
    }
    return std::nullopt;
}

std::optional<Place> Fitter::put_first(std::initializer_list<Piece> pieces, const Wish& wish) {
    for (const Piece& piece : pieces) {
        if (const auto place = put(piece, wish)) {
            return place;
        }
    }
    return std::nullopt;
}

// The first block over a cell's head that a lamp can hang from, or 0. Rooms under a roof have it higher than their walls.
int Fitter::ceiling_over(int i, int j) const {
    constexpr int kHighest = 14;
    for (int h = 3; h <= room_.height + kHighest; ++h) {
        if (at(i, j, h) != air) {
            const Matter m = matter(i, j, h);
            return m == Matter::solid || m == Matter::other ? h : 0;
        }
    }
    return 0;
}

void Fitter::lights() {
    constexpr int kEvery = 6;   // one lamp serves this many blocks each way
    constexpr int kLowest = 3;  // clear of heads
    if (tall() < kLowest || area_ == 0) {
        return;
    }
    const Box box = bounds(cells_);
    const int across = (box.wide() + kEvery - 1) / kEvery, along = (box.deep() + kEvery - 1) / kEvery;
    const BlockId light = plain("$L"), chain = plain("iron_chain[axis=y]"), panel = plain("sea_lantern");
    // Where it is bright already: lights set into the ceiling serve as well.
    Cells sources, used;
    cells_.each([&](int i, int j) {
        if (at(i, j, room_.height) == panel) {
            sources.add(i, j);
        }
    });
    const auto bright = [&] {
        constexpr int kReach = 5;
        Cells lit = sources;
        for (int n = 0; n < kReach; ++n) {
            lit = lit | (spread(lit, false) & cells_);
        }
        return lit;
    };
    const auto hang = [&](double wish_i, double wish_j) {
        double nearest = 1e9;
        int li = -1, lj = -1;
        // Never over a stair or its foot, where heads come higher.
        cells_.each([&](int i, int j) {
            const double far = std::hypot(i - wish_i, j - wish_j);
            if (far < nearest && far <= kEvery && !used.has(i, j) && !keep_.has(i, j) && at(i, j, kLowest) == air && (at(i, j, 1) == air || matter(i, j, 1) == Matter::passable) && at(i, j, 2) == air && ceiling_over(i, j) > kLowest) {
                nearest = far, li = i, lj = j;
            }
        });
        if (li < 0) {
            return;
        }
        used.add(li, lj);
        sources.add(li, lj);
        const int over = ceiling_over(li, lj), h = over - 1 <= kLowest + 1 ? over - 1 : kLowest + 1;
        for (int k = h + 1; k < over; ++k) {
            set(li, lj, k, chain);
        }
        set(li, lj, h, light);
    };
    for (int n = 0; n < across * along; ++n) {
        const double wish_i = box.i0 + (n % across + 0.5) * box.wide() / across - 0.5, wish_j = box.j0 + (n / across + 0.5) * box.deep() / along - 0.5;
        const Cells lit = bright();
        if (!lit.has(static_cast<int>(std::lround(wish_i)), static_cast<int>(std::lround(wish_j)))) {
            hang(wish_i, wish_j);
        }
    }
    // Corners round a bend, and wherever nothing could hang in the right place.
    constexpr int kMore = 8;
    for (int n = 0; n < kMore; ++n) {
        const Cells dark = cells_.without(bright());
        if (dark.none()) {
            break;
        }
        const Box rest = bounds(flood(first_of(dark), dark));
        hang((rest.i0 + rest.i1) / 2.0, (rest.j0 + rest.j1) / 2.0);
    }
}

void Fitter::curtains() {
    if (tall() < 3) {
        return;
    }
    cells_.each([&](int i, int j) {
        for (const Dir d : all_dirs) {
            const Side& here = side(i, j, d);
            if (here.kind != Edge::wall || (here.solid & 0b1100) != 0b1100 || at(i, j, 2) != air || at(i, j, 3) != air) {
                continue;
            }
            for (const int turned : {-1, 1}) {
                const Dir along = turn(d, turned);
                const int ni = i + dx(along), nj = j + dz(along);
                if (cells_.has(ni, nj) && side(ni, nj, d).kind == Edge::glass && (side(ni, nj, d).glass & 0b1000) != 0) {
                    set(i, j, 3, words_.block("$d_wall_banner[facing=$o]", taste_, d, false));
                    return;
                }
            }
        }
    });
}

void Fitter::pictures(int most) {
    if (!room_.own_walls || most <= 0) {
        return;
    }
    static constexpr std::array<const char*, 8> kPictures{"$c_glazed_terracotta[facing=$o]", "$d_glazed_terracotta[facing=$o]", "light_blue_glazed_terracotta[facing=$o]", "yellow_glazed_terracotta[facing=$o]",
                                                          "white_glazed_terracotta[facing=$o]", "blue_glazed_terracotta[facing=$o]", "green_glazed_terracotta[facing=$o]", "magenta_glazed_terracotta[facing=$o]"};
    const BlockId partition = plain("$p");
    struct Spot {
        double order;
        int i, j;
        Dir d;
    };
    std::vector<Spot> spots;
    const std::uint64_t salt = rng_.bits();
    cells_.each([&](int i, int j) {
        for (const Dir d : all_dirs) {
            if (side(i, j, d).kind != Edge::wall || at(i + dx(d), j + dz(d), 2) != partition || at(i, j, 2) != air) {
                continue;
            }
            bool clear = true;
            for (int k = -2; k <= 2; ++k) {
                const Dir along = turn(d, 1);
                const Matter beside = matter(i + dx(d) + dx(along) * k, j + dz(d) + dz(along) * k, 2);
                clear = clear && (std::abs(k) == 2 ? beside != Matter::door : beside == Matter::solid);  // keeps clear of doors and the numbers beside them
            }
            // Not where the wall meets another one end on, where only half a picture would show.
            clear = clear && matter(i + 2 * dx(d), j + 2 * dz(d), 2) != Matter::solid;
            if (clear) {
                spots.push_back({unit_at(salt, i, static_cast<int>(d), j), i, j, d});
            }
        }
    });
    std::ranges::sort(spots, {}, &Spot::order);
    std::vector<Spot> hung;
    for (const Spot& s : spots) {
        if (static_cast<int>(hung.size()) >= most) {
            break;
        }
        if (std::ranges::any_of(hung, [&](const Spot& other) { return std::abs(other.i - s.i) + std::abs(other.j - s.j) < 4; })) {
            continue;
        }
        set(s.i + dx(s.d), s.j + dz(s.d), 2, words_.block(kPictures[static_cast<std::size_t>(rng_.pick(0, 7))], taste_, s.d, false));
        hung.push_back(s);
    }
}

void Fitter::rug_everywhere(const char* carpet) {
    const BlockId rug = plain(carpet);
    cells_.without(taken_).each([&](int i, int j) {
        if (at(i, j, 1) == air && matter(i, j, 0) == Matter::solid) {
            set(i, j, 1, rug);
        }
    });
}

void Fitter::hide_lamps_in_floor(const char* carpet) {
    const BlockId rug = plain(carpet), lamp = plain("sea_lantern");
    cells_.each([&](int i, int j) {
        if (at(i, j, 0) == lamp && at(i, j, 1) == air) {
            set(i, j, 1, rug);
        }
    });
}

void Fitter::floor(const char* state) {
    const BlockId tile = plain(state), lamp = plain("sea_lantern");
    cells_.each([&](int i, int j) {
        if (matter(i, j, 0) == Matter::solid && at(i, j, 0) != lamp) {
            set(i, j, 0, tile);
        }
    });
}

Furnished Fitter::result() const {
    Furnished out{{room_.x0, room_.floor + 1, room_.z0}, pieces_, true};
    const Cells free = cells_.without(taken_);
    const Cells start = first_of(keep_.none() ? free : keep_);
    start.each([&](int i, int j) { out.stand = {room_.x0 + i, room_.floor + 1, room_.z0 + j}; });
    out.open = !free.none() && flood(start, free) == free;
    return out;
}

}  // namespace interior
