#include "real/racing_and_zoos.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/noise.hpp"
#include "real/airfields.hpp"
#include "real/shapes.hpp"
#include "real/site.hpp"
#include "real/streets.hpp"
#include "real/strips.hpp"

namespace real {

namespace {

constexpr int kHeadroom = 3;

// The columns of the region and of the land round it that lie on something: 0 for none.
struct Mask {
    explicit Mask(const World& w) : x0(w.x0() - kPad), z0(w.z0() - kPad), cells(static_cast<std::size_t>(kWide) * kWide) {}
    static constexpr int kWide = region_size + 2 * kPad;
    int x0, z0;
    std::vector<char> cells;
    bool has(int x, int z) const { return x >= x0 && z >= z0 && x < x0 + kWide && z < z0 + kWide; }
    char at(int x, int z) const { return has(x, z) ? cells[index(x, z)] : char{}; }
    void put(int x, int z, char what) { cells[index(x, z)] = what; }
    std::size_t index(int x, int z) const { return static_cast<std::size_t>(z - z0) * kWide + static_cast<std::size_t>(x - x0); }
    // Calls for every column of the box that the mask covers.
    template <typename F>
    void each(const Box& box, F&& call) const {
        for (int z = std::max(z0, column(box.z0)); z <= std::min(z0 + kWide - 1, column(box.z1)); ++z) {
            for (int x = std::max(x0, column(box.x0)); x <= std::min(x0 + kWide - 1, column(box.x1)); ++x) {
                call(x, z);
            }
        }
    }
    // Does one of the eight columns beside it differ from `what`, or for `same` agree with it?
    bool beside(int x, int z, char what, bool same) const {
        for (int oz = -1; oz <= 1; ++oz) {
            for (int ox = -1; ox <= 1; ++ox) {
                if ((ox != 0 || oz != 0) && has(x + ox, z + oz) && (at(x + ox, z + oz) == what) == same) {
                    return true;
                }
            }
        }
        return false;
    }
};

class Grounds {
public:
    Grounds(World& world, Ground& ground) : w_(world), g_(ground) {}
    void circuits(std::span<const AirStrip> all);
    void gallops(std::span<const AirStrip> all);
    void enclosure(const AirStrip& pen);

private:
    bool open(int x, int z) const { return g_.cover.has(x, z) && g_.cover.at(x, z) == Cover::green; }
    int floor_at(int x, int z) const { return kSea + Ground::floor_half(g_.top.at(x, z)); }
    void set(int x, int y, int z, BlockId block) {
        if (w_.inside(x, y, z)) {
            w_.set(x, y, z, block);
        }
    }
    void surface(int x, int z, BlockId block) {
        const int y = floor_at(x, z);
        set(x, y, z, block);
        for (int h = 1; h <= kHeadroom; ++h) {
            set(x, y + h, z, air);
        }
    }
    void close(const std::vector<std::pair<int, int>>& columns, int around) {
        for (const auto& [x, z] : columns) {
            for (int oz = -around; oz <= around; ++oz) {
                for (int ox = -around; ox <= around; ++ox) {
                    if (open(x + ox, z + oz)) {
                        g_.cover.at(x + ox, z + oz) = Cover::lane;
                    }
                }
            }
        }
    }
    bool animal(std::string_view kind, int x, int z, bool along_x);
    void name(const std::string& text, int x, int z, int out_x, int out_z);

    World& w_;
    Ground& g_;
};

void Grounds::circuits(std::span<const AirStrip> all) {
    constexpr double kSealed = 12, kDirt = 7, kBend = 12, kKerb = 2;  // the widths where the map gives none; a kerb's stripe
    const double sharp = std::cos(18 * 3.14159265 / 180);               // the turn over kBend either way that gets kerbs
    const BlockId tar = w_.id("gray_concrete"), earth = w_.id("packed_mud"), white = w_.id("white_concrete"), red = w_.id("red_concrete");
    std::vector<std::pair<int, int>> laid;
    Mask done(w_);
    for (const AirStrip& s : all) {
        const double half = (s.width > 0 ? s.width : s.grass ? kDirt : kSealed) / 2;
        if (s.kind != StripKind::circuit || !reaches(w_, s.points, half + kPad)) {
            continue;
        }
        const double length = length_of(s.points);
        for (std::size_t i = 0; i + 1 < s.points.size(); ++i) {
            const Line piece{s.points[i], s.points[i + 1]};
            done.each(box_of(piece).wider(half), [&](int x, int z) {
                if (!open(x, z) || on_line(piece, x + 0.5, z + 0.5).off > half) {
                    return;
                }
                const OnLine here = on_line(s.points, x + 0.5, z + 0.5);
                const bool edge = !s.grass && here.off > half - 1;
                // Where two layouts share or cross a track, the surface of one covers the edge of the other.
                if (done.at(x, z) == 2 || (done.at(x, z) == 1 && edge)) {
                    return;
                }
                done.put(x, z, edge ? 1 : 2);
                laid.emplace_back(x, z);
                BlockId top = s.grass ? earth : tar;
                if (edge) {
                    const Metres a = place_at(s.points, std::max(0.0, here.along - kBend)), b = place_at(s.points, std::min(length, here.along + kBend));
                    const double ax = here.at.x - a.x, az = here.at.z - a.z, bx = b.x - here.at.x, bz = b.z - here.at.z, sizes = std::hypot(ax, az) * std::hypot(bx, bz);
                    const bool bend = sizes > 1 && (ax * bx + az * bz) / sizes < sharp;
                    top = bend && std::fmod(here.along, 2 * kKerb) < kKerb ? red : white;
                }
                surface(x, z, top);
            });
        }
    }
    close(laid, 2);
}

void Grounds::gallops(std::span<const AirStrip> all) {
    constexpr double kGallop = 14, kMown = 16, kGapEvery = 90, kGap = 3;
    constexpr char kTurf = 1, kLight = 2, kEarth = 3;
    Mask track(w_), rail(w_);
    std::vector<const AirStrip*> near;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const AirStrip& s = all[i];
        const bool area = s.kind == StripKind::turf;
        const double half = area ? 0 : (s.width > 0 ? s.width : kGallop) / 2;
        if ((!area && s.kind != StripKind::gallop) || !reaches(w_, s.points, half + kPad)) {
            continue;
        }
        Outline shape;
        Line edge = s.points;
        if (area) {
            shape.outer = s.points;
            for (std::size_t k = i + 1; k < all.size() && all[k].kind == StripKind::turf_hole; ++k) {
                shape.holes.push_back(all[k].points);
            }
            edge.push_back(edge.front());
        }
        const auto take = [&](int x, int z, double way) {
            const char what = s.grass ? kEarth : std::fmod(way, 2 * kMown) < kMown ? kTurf : kLight;
            if (track.at(x, z) == 0 || (track.at(x, z) == kEarth && !s.grass)) {
                track.put(x, z, what);
            }
        };
        if (area) {
            track.each(box_of(edge), [&](int x, int z) {
                if (inside(shape, {x + 0.5, z + 0.5})) {
                    take(x, z, on_line(edge, x + 0.5, z + 0.5).along);
                }
            });
        } else {
            for (std::size_t k = 0; k + 1 < edge.size(); ++k) {
                const Line piece{edge[k], edge[k + 1]};
                track.each(box_of(piece).wider(half), [&](int x, int z) {
                    if (on_line(piece, x + 0.5, z + 0.5).off <= half) {
                        take(x, z, on_line(edge, x + 0.5, z + 0.5).along);
                    }
                });
            }
        }
        near.push_back(&s);
    }
    if (near.empty()) {
        return;
    }
    const BlockId turf = w_.id("grass_block[snowy=false]"), light = w_.id("moss_block"), earth = w_.id("packed_mud"), post = w_.id("pale_oak_fence");
    std::vector<std::pair<int, int>> laid;
    for (int z = track.z0; z < track.z0 + Mask::kWide; ++z) {
        for (int x = track.x0; x < track.x0 + Mask::kWide; ++x) {
            if (!open(x, z)) {
                continue;
            }
            if (const char what = track.at(x, z); what != 0) {
                surface(x, z, what == kEarth ? earth : what == kLight ? light : turf);
                laid.emplace_back(x, z);
            } else if (track.beside(x, z, 0, false)) {
                laid.emplace_back(x, z);
                // The white rail, with a way through now and then.
                double off = 1e9, way = 0;
                for (const AirStrip* s : near) {
                    if (const OnLine here = on_line(s->points, x + 0.5, z + 0.5); here.off < off) {
                        off = here.off, way = here.along;
                    }
                }
                if (std::fmod(way, kGapEvery) >= kGap) {
                    set(x, floor_at(x, z) + 1, z, post);
                }
            }
        }
    }
    close(laid, 2);
}

// What a pen is like, by a word in the animal's name.
struct Pen {
    std::string_view word;
    enum Floor : std::uint8_t { grass, dirt, sand, pond } floor;
    bool high;                // behind bars twice a person's height
    std::string_view figure;  // which of the large animals stand in it
};
constexpr std::array kPens{Pen{"elephant", Pen::dirt, false, "elephant"}, Pen{"giraffe", Pen::dirt, false, "giraffe"}, Pen{"zebra", Pen::dirt, false, "zebra"},
    Pen{"hippo", Pen::pond, false, ""}, Pen{"seal", Pen::pond, false, ""}, Pen{"penguin", Pen::pond, false, ""}, Pen{"otter", Pen::pond, false, ""}, Pen{"turtle", Pen::pond, false, ""},
    Pen{"pelican", Pen::pond, false, ""}, Pen{"crocodile", Pen::pond, true, ""}, Pen{"platypus", Pen::pond, false, ""},
    Pen{"meerkat", Pen::sand, false, ""}, Pen{"tortoise", Pen::sand, false, ""}, Pen{"camel", Pen::sand, false, ""}, Pen{"lion", Pen::dirt, true, ""},
    Pen{"rhino", Pen::dirt, false, ""}, Pen{"tiger", Pen::grass, true, ""}, Pen{"leopard", Pen::grass, true, ""}, Pen{"gorilla", Pen::grass, true, ""}, Pen{"orang", Pen::grass, true, ""},
    Pen{"monkey", Pen::grass, true, ""}, Pen{"mandrill", Pen::grass, true, ""}, Pen{"baboon", Pen::dirt, true, ""}, Pen{"lemur", Pen::grass, true, ""}, Pen{"dingo", Pen::dirt, true, ""},
    Pen{"bird", Pen::grass, true, ""}, Pen{"aviary", Pen::grass, true, ""}, Pen{"bear", Pen::grass, true, ""}, Pen{"wolf", Pen::grass, true, ""}, Pen{"cheetah", Pen::grass, true, ""}};

void Grounds::enclosure(const AirStrip& pen) {
    constexpr int kHigh = 3, kNet = 6, kNetEvery = 5, kHerd = 9;
    if (!reaches(w_, pen.points, kPad) || pen.points.size() < 4) {
        return;
    }
    std::string word = pen.ref;
    std::ranges::transform(word, word.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
    const auto known = std::ranges::find_if(kPens, [&](const Pen& p) { return word.contains(p.word); });
    const Pen look = known == kPens.end() ? Pen{"", Pen::grass, false, ""} : *known;
    const bool net = word.contains("aviary");
    const int high = net ? kNet : look.high ? kHigh : 1;
    Mask in(w_);
    std::vector<std::pair<int, int>> columns, fence;
    in.each(box_of(pen.points), [&](int x, int z) {
        if (inside(pen.points, {x + 0.5, z + 0.5})) {
            in.put(x, z, 1);
            columns.emplace_back(x, z);
        }
    });
    const auto rim = [&](int x, int z) { return in.at(x, z) != 0 && in.beside(x, z, 0, true); };
    const BlockId dirt = w_.id("packed_mud"), rough = w_.id("coarse_dirt"), sand = w_.id("smooth_sandstone"), water = w_.id("water[level=0]"), bed = w_.id("mud"), bars = w_.id("iron_bars"), wood = w_.id("spruce_fence");
    for (const auto& [x, z] : columns) {
        if (!open(x, z)) {
            continue;
        }
        const int y = floor_at(x, z);
        if (rim(x, z)) {
            fence.emplace_back(x, z);
            for (int h = 1; h <= std::max(high, kHeadroom); ++h) {
                set(x, y + h, z, h > high ? air : high > 1 ? bars : wood);
            }
            continue;
        }
        if (look.floor == Pen::dirt || look.floor == Pen::sand) {
            surface(x, z, look.floor == Pen::sand ? sand : hash_at(0x200, x, 0, z) % 5 == 0 ? rough : dirt);
        } else if (look.floor == Pen::pond) {
            // Only where the land is level all round, so that the water stays where it is.
            constexpr int kBank = 3;
            bool level = true;
            for (int oz = -kBank; oz <= kBank && level; ++oz) {
                for (int ox = -kBank; ox <= kBank && level; ++ox) {
                    level = in.at(x + ox, z + oz) != 0 && open(x + ox, z + oz) && floor_at(x + ox, z + oz) == y;
                }
            }
            if (level) {
                surface(x, z, water);
                set(x, y - 1, z, bed);
            }
        }
        if (net && (x % kNetEvery == 0 || z % kNetEvery == 0)) {
            set(x, y + kNet, z, bars);
        }
    }
    // The large animals, before the ground is closed. Each stands in its own square of the map, so both regions of a border agree.
    if (!look.figure.empty()) {
        std::vector<std::pair<int, int>> stand;
        for (const auto& [x, z] : columns) {
            if (x % kHerd == 0 && z % kHerd == 0 && hash_at(0x201, x, 0, z) % 3 == 0 && animal(look.figure, x, z, hash_at(0x202, x, 0, z) % 2 == 0)) {
                stand.emplace_back(x, z);
            }
        }
        close(stand, 6);
    }
    // One gate in the middle of the longest side, where the fence runs straight, with the animal's name beside it.
    std::size_t longest = 0;
    for (std::size_t i = 0; i + 1 < pen.points.size(); ++i) {
        if (distance(pen.points[i], pen.points[i + 1]) > distance(pen.points[longest], pen.points[longest + 1])) {
            longest = i;
        }
    }
    const Metres a = pen.points[longest], b = pen.points[longest + 1], middle{(a.x + b.x) / 2, (a.z + b.z) / 2};
    double best = 12;
    int gate_x = 0, gate_z = 0, out_x = 0, out_z = 0;
    for (const auto& [x, z] : fence) {
        const double off = std::hypot(x + 0.5 - middle.x, z + 0.5 - middle.z);
        for (const auto& [ox, oz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
            const bool straight = rim(x + oz, z + ox) && rim(x - oz, z - ox) && in.at(x + ox, z + oz) == 0 && in.at(x - ox, z - oz) != 0 && !rim(x - ox, z - oz);
            if (off < best && straight) {
                best = off, gate_x = x, gate_z = z, out_x = ox, out_z = oz;
            }
        }
    }
    close(fence, 1);
    if (out_x != 0 || out_z != 0) {
        set(gate_x, floor_at(gate_x, gate_z) + 1, gate_z, w_.id(std::format("spruce_fence_gate[facing={},in_wall=false,open=false,powered=false]", out_z != 0 ? "north" : "east")));
        if (high > 1) {
            set(gate_x, floor_at(gate_x, gate_z) + 2, gate_z, air);
        }
        if (!pen.ref.empty()) {
            name(pen.ref, gate_x + out_x + 2 * out_z, gate_z + out_z + 2 * out_x, out_x, out_z);
        }
    }
}

void Grounds::name(const std::string& text, int x, int z, int out_x, int out_z) {
    int y = 0;
    if (!w_.inside(x, w_.bottom(), z) || !stand_on(w_, g_, x, z, y)) {
        return;
    }
    std::string shown = text;
    shown[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(shown[0])));
    w_.set(x, y, z, w_.id(std::format("spruce_sign[rotation={},waterlogged=false]", out_z > 0 ? 0 : out_x < 0 ? 4 : out_z < 0 ? 8 : 12)));
    w_.write_on(x, y, z, built::sign_of(shown, Dye::white));
}

// Block by block: how far along from the tail, how high, how far across.
bool Grounds::animal(std::string_view kind, int x, int z, bool along_x) {
    struct Part {
        int along, up, across;
        std::string_view block;
    };
    static constexpr std::string_view kHide = "andesite", kLeg = "andesite_wall", kCoat = "yellow_terracotta", kSpot = "orange_terracotta", kWhite = "white_wool", kBlack = "black_wool";
    static constexpr std::array kElephant{Part{0, 0, 0, kHide}, Part{0, 0, 2, kHide}, Part{3, 0, 0, kHide}, Part{3, 0, 2, kHide},
        Part{0, 1, 0, kHide}, Part{0, 1, 1, kHide}, Part{0, 1, 2, kHide}, Part{1, 1, 0, kHide}, Part{1, 1, 1, kHide}, Part{1, 1, 2, kHide}, Part{2, 1, 0, kHide}, Part{2, 1, 1, kHide}, Part{2, 1, 2, kHide}, Part{3, 1, 0, kHide}, Part{3, 1, 1, kHide}, Part{3, 1, 2, kHide},
        Part{0, 2, 1, kHide}, Part{1, 2, 0, kHide}, Part{1, 2, 1, kHide}, Part{1, 2, 2, kHide}, Part{2, 2, 0, kHide}, Part{2, 2, 1, kHide}, Part{2, 2, 2, kHide}, Part{3, 2, 1, kHide},
        Part{4, 2, 1, kHide}, Part{4, 2, 0, kLeg}, Part{4, 2, 2, kLeg}, Part{5, 2, 1, kHide}, Part{5, 1, 1, kLeg}, Part{5, 0, 1, kLeg}};
    static constexpr std::array kGiraffe{Part{0, 0, 0, "birch_fence"}, Part{0, 1, 0, "birch_fence"}, Part{2, 0, 0, "birch_fence"}, Part{2, 1, 0, "birch_fence"},
        Part{0, 2, 0, kCoat}, Part{1, 2, 0, kSpot}, Part{2, 2, 0, kCoat}, Part{2, 3, 0, kSpot}, Part{2, 4, 0, kCoat}, Part{3, 4, 0, kSpot}};
    static constexpr std::array kZebra{Part{0, 0, 0, "diorite_wall"}, Part{2, 0, 0, "diorite_wall"}, Part{0, 1, 0, kWhite}, Part{1, 1, 0, kBlack}, Part{2, 1, 0, kWhite}, Part{3, 2, 0, kBlack}, Part{2, 2, 0, kWhite}};
    const std::span<const Part> parts = kind == "elephant" ? std::span<const Part>(kElephant) : kind == "giraffe" ? std::span<const Part>(kGiraffe) : std::span<const Part>(kZebra);
    const auto place = [&](const Part& p) { return along_x ? std::pair{x + p.along, z + p.across} : std::pair{x + p.across, z + p.along}; };
    int y = 0;
    for (const Part& p : parts) {
        const auto [px, pz] = place(p);
        if (!open(px, pz)) {
            return false;
        }
        y = std::max(y, floor_at(px, pz) + 1);
    }
    for (const Part& p : parts) {
        const auto [px, pz] = place(p);
        const BlockId block = w_.id(p.block);
        for (int down = p.up == 0 ? floor_at(px, pz) + 1 : y + p.up; down <= y + p.up; ++down) {
            set(px, down, pz, block);
        }
    }
    return true;
}

}  // namespace

void lay_grounds(World& world, Ground& ground, const TileLines& lines) {
    if (lines.grounds == nullptr) {
        return;
    }
    Grounds grounds(world, ground);
    grounds.circuits(lines.grounds->strips);
    grounds.gallops(lines.grounds->strips);
    for (const AirStrip& s : lines.grounds->strips) {
        if (s.kind == StripKind::enclosure) {
            grounds.enclosure(s);
        }
    }
}

}  // namespace real
