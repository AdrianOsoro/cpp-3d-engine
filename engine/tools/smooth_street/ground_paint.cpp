#include "engine/tools/smooth_street/ground_paint.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <thread>

#include "engine/tools/smooth_street/road_things.hpp"
#include "engine/view/noise.hpp"

namespace street {

using engine::chance;

namespace {

using Colour = std::array<float, 3>;
Colour times(Colour c, float by) { return {c[0] * by, c[1] * by, c[2] * by}; }
Colour times(Colour c, Colour by) { return {c[0] * by[0], c[1] * by[1], c[2] * by[2]}; }
Colour mixed(Colour a, Colour b, float t) { return {std::lerp(a[0], b[0], t), std::lerp(a[1], b[1], t), std::lerp(a[2], b[2], t)}; }
float ramp(float from, float into, float x) {
    const float t = std::clamp((x - from) / (into - from), 0.0F, 1.0F);
    return t * t * (3 - 2 * t);
}

// Soft noise over the whole city, 0 to 1, whose lumps are `wide` metres.
float lumps(double u, double v, double wide, std::uint32_t kind) {
    const double x = u / wide, y = v / wide;
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
    const auto soft = [](double t) { return static_cast<float>(t * t * (3 - 2 * t)); };
    const float a = soft(x - i), b = soft(y - j);
    return std::lerp(std::lerp(chance(i, j, kind), chance(i + 1, j, kind), a), std::lerp(chance(i, j + 1, kind), chance(i + 1, j + 1, kind), a), b);
}

enum class Lies : std::uint8_t { other, asphalt, bed, slabs, kerb, stop };
struct Texel {
    std::array<std::uint8_t, 3> colour{};
    std::uint8_t rough = 255, metal = 0, shade = 255;
    Lies lies = Lies::other;
};
std::uint8_t byte_of(float part) {
    const float up = std::clamp(part, 0.0F, 1.0F) * 255 + 0.5F;  // lround() is a call, and this is asked for each point of many millions
    return static_cast<std::uint8_t>(up);
}

struct Papers {  // the scans, each as fine as the tile that is painted
    Scan dark, tarred, concrete, rough_concrete, stone;
};

class Canvas {
public:
    Canvas(const Land& land, const Papers& from, int tile, int edge) : land_(land), from_(from), edge_(edge), per_(kTileWide / edge), all_(static_cast<std::size_t>(edge) * static_cast<std::size_t>(edge)) {
        const Point corner = corner_of_tile(tile);
        u0_ = corner.x, v0_ = corner.z;
    }

    void lay_base() {
        for (int y = 0; y < edge_; ++y) {
            for (int x = 0; x < edge_; ++x) {
                base(at(x, y), u_of(x), v_of(y));
            }
        }
    }
    void wear() {
        // Two tracks in each lane, smooth and dark from rubber, and between them what drips from cars.
        constexpr double kLane = 3.2;
        for (const Roadway& road : land_.roads()) {
            for (int lane = 0; lane < road.lanes; ++lane) {
                const double middle = (lane + 0.5 - road.lanes * 0.5) * kLane;
                for (const auto& [aside, half, dark, rough] : {std::array{-0.78, 0.34, 0.84, 0.74}, {0.78, 0.34, 0.84, 0.74}, {0.0, 0.30, 0.90, 0.92}}) {
                    along(road.line, middle + aside, half + 0.25, [&, half = half, dark = dark, rough = rough](Texel& t, double u, double v, double away) {
                        if (t.lies == Lies::asphalt) {
                            const float by = (1 - ramp(static_cast<float>(half) * 0.4F, static_cast<float>(half) + 0.25F, static_cast<float>(away))) * (0.45F + 0.75F * lumps(u, v, 2.4, 41));
                            shade(t, std::lerp(1.0F, static_cast<float>(dark), by)), t.rough = byte_of(static_cast<float>(t.rough) / 255 * std::lerp(1.0F, static_cast<float>(rough), by));
                        }
                    });
                }
            }
        }
    }
    void mend() {
        constexpr double kCell = 8;
        cells(kCell, 6, [&](int i, int j) {
            const auto lot = [&](std::uint32_t kind) { return chance(i, j, 50 + kind); };
            if (lot(0) > 0.80F) {
                return;
            }
            // A square repair, or a long trench where a pipe was laid.
            const bool trench = lot(1) < 0.4F, turned = lot(2) < 0.5F;
            double long_ = trench ? 5 + 9 * lot(3) : 0.9 + 2.6 * lot(3), wide = trench ? 0.45 + 0.35 * lot(4) : 0.8 + 1.8 * lot(4);
            if (turned) {
                std::swap(long_, wide);
            }
            const double cu = (i + static_cast<double>(lot(5))) * kCell, cv = (j + static_cast<double>(lot(6))) * kCell;
            const float tone = lot(7) < 0.72F ? 0.62F + 0.20F * lot(8) : 1.10F + 0.12F * lot(8);
            over(cu - long_ / 2 - 0.1, cu + long_ / 2 + 0.1, cv - wide / 2 - 0.1, cv + wide / 2 + 0.1, [&](Texel& t, double u, double v) {
                if (t.lies != Lies::asphalt) {
                    return;
                }
                const double wobble = 0.03 * (static_cast<double>(lumps(u, v, 0.5, 60)) - 0.5);
                const auto in = static_cast<float>(std::min(long_ / 2 - std::abs(u - cu), wide / 2 - std::abs(v - cv)) + wobble);
                if (in > 0.0F) {
                    // Newer asphalt: finer stones, and the seam round it was sealed with bitumen.
                    const Colour grain = from_.tarred.detail(static_cast<float>(u / 2.2), static_cast<float>(v / 2.2));
                    const float level = 0.40F * tone * (0.94F + 0.12F * lumps(u, v, 1.1, 61));
                    paint(t, times(mixed({0.98F, 1.0F, 1.02F}, {1.04F, 1.0F, 0.95F}, lot(9)), times(grain, level)), 0.85F);
                }
                const float seam = (1 - ramp(0.016F, 0.045F, std::abs(in))) * ramp(0.12F, 0.3F, lumps(u, v, 0.9, 62));
                if (seam > 0) {
                    cover(t, {0.13F, 0.13F, 0.135F}, seam * 0.9F, 0.42F);
                }
            });
        });
    }
    void crack() {
        constexpr double kCell = 4.5;
        cells(kCell, 3, [&](int i, int j) {
            const auto lot = [&](std::uint32_t kind) { return chance(i, j, 70 + kind); };
            if (lot(0) > 0.68F) {
                return;
            }
            const bool sealed = lot(1) < 0.28F;
            double u = (i + static_cast<double>(lot(2))) * kCell, v = (j + static_cast<double>(lot(3))) * kCell, turn = static_cast<double>(lot(4)) * 6.283;
            const int steps = 10 + static_cast<int>(lot(5) * 30);
            for (int k = 0; k < steps; ++k) {
                turn += (static_cast<double>(chance(i * 64 + k, j, 76)) - 0.5) * 1.1;
                const double nu = u + 0.16 * std::cos(turn), nv = v + 0.16 * std::sin(turn);
                const float half = sealed ? 0.022F : 0.006F + 0.008F * chance(i * 64 + k, j, 77), dark = sealed ? 0.85F : 0.65F;
                segment({u, v}, {nu, nv}, static_cast<double>(half) + per_, [&](Texel& t, double, double, double away) {
                    if (t.lies == Lies::asphalt || (t.lies == Lies::bed && !sealed)) {
                        const float there = std::clamp((half - static_cast<float>(away)) / static_cast<float>(per_) + 0.5F, 0.0F, 1.0F) * std::min(1.0F, half * 2 / static_cast<float>(per_)) * dark;
                        cover(t, {0.10F, 0.10F, 0.10F}, there, sealed ? 0.4F : 0.95F);
                    }
                });
                u = nu, v = nv;
            }
        });
    }
    // Where the ground below has given way the asphalt breaks into pieces as large as a hand, and dust gathers between them.
    void crumble() {
        constexpr double kCell = 9, kPiece = 0.17;
        cells(kCell, 1, [&](int i, int j) {
            const auto lot = [&](std::uint32_t kind) { return chance(i, j, 140 + kind); };
            if (lot(0) > 0.5F) {
                return;
            }
            const double cu = (i + static_cast<double>(lot(1))) * kCell, cv = (j + static_cast<double>(lot(2))) * kCell, a = 0.5 + 1.6 * static_cast<double>(lot(3)), b = 0.35 + 0.7 * static_cast<double>(lot(4));
            over(cu - a, cu + a, cv - b, cv + b, [&](Texel& t, double u, double v) {
                const auto away = static_cast<float>(std::hypot((u - cu) / a, (v - cv) / b)) + 0.5F * (lumps(u, v, 0.4, 145) - 0.5F);
                if (t.lies != Lies::asphalt || away > 1) {
                    return;
                }
                const int x = static_cast<int>(std::floor(u / kPiece)), y = static_cast<int>(std::floor(v / kPiece));
                double first = 9, second = 9;  // the two nearest middles of pieces: between them runs the crack
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const double d = std::hypot((x + dx + static_cast<double>(chance(x + dx, y + dy, 146))) * kPiece - u, (y + dy + static_cast<double>(chance(x + dx, y + dy, 147))) * kPiece - v);
                        second = d < first ? first : std::min(second, d), first = std::min(first, d);
                    }
                }
                const float there = 1 - ramp(0.55F, 1.0F, away);
                shade(t, 1 - 0.14F * there);
                cover(t, {0.11F, 0.105F, 0.10F}, (1 - ramp(0.003F, 0.013F, static_cast<float>(second - first))) * there * 0.8F, 0.95F);
            });
        });
    }
    void stain() {
        cells(1.7, 1, [&](int i, int j) {
            const auto lot = [&](std::uint32_t kind) { return chance(i, j, 90 + kind); };
            if (lot(0) > 0.42F) {
                return;
            }
            const double cu = (i + static_cast<double>(lot(1))) * 1.7, cv = (j + static_cast<double>(lot(2))) * 1.7;
            const float radius = 0.04F + 0.30F * lot(3) * lot(3) * lot(3), dark = 0.25F + 0.4F * lot(4);
            over(cu - 0.5, cu + 0.5, cv - 0.5, cv + 0.5, [&](Texel& t, double u, double v) {
                const auto away = static_cast<float>(std::hypot(u - cu, v - cv)) * (0.6F + 0.8F * lumps(u, v, 0.14, 95));
                const float there = (1 - ramp(radius * 0.5F, radius, away)) * dark;
                if (there > 0 && (t.lies == Lies::asphalt || t.lies == Lies::bed)) {
                    cover(t, {0.14F, 0.13F, 0.12F}, there, 0.5F);
                } else if (there > 0 && t.lies != Lies::other) {  // something was spilt on the stones
                    cover(t, {0.24F, 0.22F, 0.20F}, there * 0.55F, 0.6F);
                }
            });
        });
        cells(0.45, 0, [&](int i, int j) {  // gum, trodden flat: grey and dark, or still pale
            const auto lot = [&](std::uint32_t kind) { return chance(i, j, 100 + kind); };
            if (lot(0) > 0.45F) {
                return;
            }
            const double cu = (i + static_cast<double>(lot(1))) * 0.45, cv = (j + static_cast<double>(lot(2))) * 0.45;
            const float radius = 0.009F + 0.011F * lot(3), pale = lot(4) < 0.25F ? 0.62F : 0.22F;
            over(cu - 0.04, cu + 0.04, cv - 0.04, cv + 0.04, [&](Texel& t, double u, double v) {
                if (t.lies == Lies::slabs || t.lies == Lies::stop || t.lies == Lies::kerb) {
                    const float away = static_cast<float>(std::hypot(u - cu, v - cv));
                    cover(t, {pale, pale, pale * 0.97F}, (1 - ramp(radius * 0.7F, radius * 1.1F, away)) * 0.7F, 0.7F);
                }
            });
        });
    }
    void rails() {
        constexpr double kGauge = 1.435;
        for (const Line& track : land_.tracks()) {
            for (const double side : {-1.0, 1.0}) {
                along(track, side * (kGauge / 2 + 0.03), 0.34, [&](Texel& t, double u, double v, double away) {
                    const auto far = static_cast<float>(away);
                    const float grime = (1 - ramp(0.06F, 0.34F, far)) * (0.35F + 0.5F * lumps(u, v, 0.7, 111));
                    cover(t, {0.20F, 0.165F, 0.135F}, grime, 0.75F);  // rust and grease
                    if (far > 0.055F && far < 0.085F) {  // the filling beside the rail has come loose
                        cover(t, {0.10F, 0.09F, 0.085F}, 0.8F, 0.9F);
                    }
                });
            }
        }
    }
    void lines(const std::vector<PaintedLine>& all) {
        for (const PaintedLine& line : all) {
            const Colour colour = line.yellow ? Colour{0.80F, 0.58F, 0.16F} : Colour{0.78F, 0.77F, 0.73F};
            const Point a{dot(line.from, kAlongFlinders), dot(line.from, kAlongSwanston)}, b{dot(line.into, kAlongFlinders), dot(line.into, kAlongSwanston)};
            segment(a, b, line.half + 0.03, [&](Texel& t, double u, double v, double away) {
                if (t.lies != Lies::asphalt && t.lies != Lies::bed) {
                    return;
                }
                const auto in = static_cast<float>(line.half - away) + 0.012F * (lumps(u, v, 0.09, 121) - 0.5F);
                // It comes off first where tyres go, and from the tops of the stones.
                const float stones = from_.dark.detail(static_cast<float>(u / 2), static_cast<float>(v / 2))[1], worn = 0.55F * lumps(u, v, 1.5, 122) + 0.3F * lumps(u, v, 0.22, 123) + 0.22F * lumps(u, v, 0.035, 124) + 0.16F * (stones - 1);
                const float there = ramp(-0.004F, 0.008F, in) * (1 - ramp(0.50F, 0.66F, worn));
                const float dirt = 0.82F + 0.18F * lumps(u, v, 0.5, 125);
                cover(t, times(colour, dirt * (0.9F + 0.1F * stones)), there * 0.94F, 0.62F);
            });
        }
    }
    void round_covers(const std::vector<ShaftCover>& covers) {
        for (const ShaftCover& one : covers) {
            const double cu = dot(one.at, kAlongFlinders), cv = dot(one.at, kAlongSwanston), reach = one.half + 0.3;
            over(cu - reach, cu + reach, cv - reach, cv + reach, [&](Texel& t, double u, double v) {
                const double du = std::abs(u - cu), dv = std::abs(v - cv), away = one.round ? std::hypot(du, dv) - one.half : std::max(du - one.half * 1.5, dv - one.half);
                const auto far = static_cast<float>(away) + 0.04F * (lumps(u, v, 0.2, 131) - 0.5F);
                if (far > -0.1F && far < 0.16F && t.lies != Lies::other) {  // set in a collar of concrete
                    cover(t, {0.40F, 0.39F, 0.37F}, (1 - ramp(0.11F, 0.15F, far)) * 0.75F, 0.85F);
                }
            });
        }
    }

    GroundPicture done(int tile) const {
        GroundPicture out{.tile = tile, .colour = {edge_, edge_, {}}, .arm = {.width = edge_, .height = edge_, .rgba = {}}};
        out.colour.rgba.reserve(all_.size() * 4), out.arm.rgba.reserve(all_.size() * 4);
        for (const Texel& t : all_) {
            out.colour.rgba.insert(out.colour.rgba.end(), {t.colour[0], t.colour[1], t.colour[2], 255});
            out.arm.rgba.insert(out.arm.rgba.end(), {t.shade, t.rough, t.metal, 255});
        }
        return out;
    }

private:
    Texel& at(int x, int y) { return all_[static_cast<std::size_t>(y) * static_cast<std::size_t>(edge_) + static_cast<std::size_t>(x)]; }
    double u_of(int x) const { return u0_ + (x + 0.5) * per_; }
    double v_of(int y) const { return v0_ + (y + 0.5) * per_; }

    static void paint(Texel& t, Colour c, float rough) {
        for (std::size_t k = 0; k < 3; ++k) {
            t.colour[k] = byte_of(c[k]);
        }
        t.rough = byte_of(rough);
    }
    static void shade(Texel& t, float by) {
        for (std::uint8_t& c : t.colour) {
            c = byte_of(static_cast<float>(c) / 255 * by);
        }
    }
    static void cover(Texel& t, Colour c, float there, float rough) {
        for (std::size_t k = 0; k < 3; ++k) {
            t.colour[k] = byte_of(std::lerp(static_cast<float>(t.colour[k]) / 255, c[k], there));
        }
        t.rough = byte_of(std::lerp(static_cast<float>(t.rough) / 255, rough, there));
    }

    void base(Texel& t, double u, double v) {
        const Land::Under under = land_.under(in_grid(u, v));
        const float wide = lumps(u, v, 7.5, 1), middle = lumps(u, v, 1.9, 2), small = lumps(u, v, 0.45, 3);
        const auto scanned = [&](const Scan& s, double turn) {  // turned a little, or the same spots would come again in rows
            const double c = std::cos(turn), r = std::sin(turn);
            return s.detail(static_cast<float>((u * c - v * r) / static_cast<double>(s.metres)), static_cast<float>((u * r + v * c) / static_cast<double>(s.metres)));
        };
        if (under.stop < 0) {
            t.lies = Lies::stop;
            const int i = static_cast<int>(std::floor(u / 0.6)), j = static_cast<int>(std::floor(v / 0.6));
            const double iu = u / 0.6 - i, iv = v / 0.6 - j, in = std::min({iu, 1 - iu, iv, 1 - iv}) * 0.6;
            const Colour grain = mixed(scanned(from_.concrete, 0.2), scanned(from_.rough_concrete, 1.1), 0.3F);
            paint(t, times(times({0.60F, 0.58F, 0.55F}, grain), (0.86F + 0.10F * chance(i, j, 5) + 0.12F * (wide - 0.5F) + 0.1F * (small - 0.5F)) * (in < 0.005 ? 0.6F : 1.0F)), 0.8F);
            return;
        }
        if (under.road < 0) {
            const float from_kerb = -under.road;
            const float dust = (1 - ramp(0.1F, 1.1F, from_kerb)) * (0.25F + 0.5F * middle) * (under.stop < 2.5F ? 0.5F : 1.0F);
            if (under.tram < 0) {
                t.lies = Lies::bed;
                // Slabs of old concrete, each cast on another day, with joints every four metres.
                const int slab = static_cast<int>(std::floor((u * 0.7 + v * 0.7) / 4));
                const double in = std::min(std::abs(std::remainder(u, 4.0)), std::abs(std::remainder(v, 4.0)));
                const Colour grain = mixed(scanned(from_.concrete, 0.35), scanned(from_.rough_concrete, 0.9), 0.25F + 0.4F * middle);
                const float bright = 0.84F + 0.10F * chance(slab, 3, 6) + 0.24F * (wide - 0.5F) + 0.14F * (middle - 0.5F) + 0.07F * (small - 0.5F);
                paint(t, times(times({0.55F, 0.535F, 0.505F}, grain), bright), 0.86F - 0.1F * middle);
                if (in < 0.012) {
                    cover(t, {0.16F, 0.15F, 0.14F}, 0.75F, 0.9F);
                }
                return;
            }
            t.lies = Lies::asphalt;
            const Colour grain = mixed(scanned(from_.dark, 0.5), scanned(from_.tarred, 2.1), ramp(0.35F, 0.65F, lumps(u, v, 3.3, 4)));
            const float sharp = 1.65F;  // the scans were taken on a dull day
            Colour own{};
            for (std::size_t k = 0; k < 3; ++k) {
                own[k] = 1 + (grain[k] - 1) * sharp;
            }
            const float bright = 0.90F + 0.36F * (wide - 0.5F) + 0.24F * (middle - 0.5F) + 0.12F * (small - 0.5F);
            paint(t, times(times(mixed({0.415F, 0.42F, 0.425F}, {0.45F, 0.44F, 0.425F}, wide), own), bright), 0.92F);
            constexpr float kGutter = 0.42F;
            if (from_kerb < kGutter && under.stop > 2.5F) {  // a channel of bluestone carries the rain to the drains
                const float along_it = static_cast<float>(std::fmod(std::abs(turns_with(u, v) ? v : u), 0.6) / 0.6);
                const Colour stone = scanned(from_.stone, 0);
                paint(t, times(times({0.38F, 0.385F, 0.39F}, stone), (0.8F + 0.3F * middle) * (along_it < 0.02F || from_kerb > kGutter - 0.015F ? 0.5F : 1.0F)), 0.7F);
            }
            cover(t, {0.35F, 0.335F, 0.305F}, dust, 0.95F);
            return;
        }
        constexpr float kKerbWide = 0.32F;
        const bool kerb = under.road < kKerbWide;
        const bool grass = !kerb && under.lawn < 0;
        if (grass || (!kerb && under.square < 0)) {
            return;  // these have pictures of their own
        }
        t.lies = kerb ? Lies::kerb : Lies::slabs;
        const Colour stone = mixed(scanned(from_.stone, kerb ? 0.0 : 0.05), scanned(from_.concrete, 0.7), 0.55F);
        float joint = 1, own = 0;
        if (kerb) {
            const double along_it = (turns_with(u, v) ? v : u) / 1.2;
            own = chance(static_cast<int>(std::floor(along_it)), 7, 8), joint = std::abs(along_it - std::round(along_it)) * 1.2 < 0.006 ? 0.45F : 1.0F;
        } else {
            // The same slabs as the relief of this stone has: eight rows of four in four metres.
            constexpr double kRow = 0.5, kLong = 1.0, kMoved = 0.37;
            const int row = static_cast<int>(std::floor(v / kRow)), in_picture = ((row % 8) + 8) % 8;
            const double along_it = u / kLong + (in_picture % 2 == 1 ? kMoved : 0), iu = along_it - std::floor(along_it), iv = v / kRow - row;
            own = chance(static_cast<int>(std::floor(along_it)), row, 9);
            joint = std::min(std::min(iu, 1 - iu) * kLong, std::min(iv, 1 - iv) * kRow) < 0.005 ? 0.42F : 1.0F;
        }
        const float tone = 0.80F + 0.28F * own + 0.16F * (wide - 0.5F) + 0.14F * (middle - 0.5F) + 0.08F * (small - 0.5F);
        const Colour blue = mixed({0.43F, 0.445F, 0.465F}, {0.47F, 0.455F, 0.435F}, ramp(0.7F, 1.0F, own));
        paint(t, times(times(blue, stone), tone * joint), 0.62F + 0.2F * middle + 0.08F * own);
        cover(t, {0.33F, 0.30F, 0.26F}, 0.35F * ramp(0.55F, 0.85F, lumps(u, v, 2.7, 10)), 0.8F);  // where many walk, or something stood
    }
    // Whether the kerb here runs along Swanston Street.
    bool turns_with(double u, double v) const {
        constexpr double kAside = 0.6;
        const auto road = [&](double du, double dv) { return land_.under(in_grid(u + du, v + dv)).road; };
        return std::abs(road(kAside, 0) - road(-kAside, 0)) > std::abs(road(0, kAside) - road(0, -kAside));
    }

    template <typename Change>
    void over(double u0, double u1, double v0, double v1, const Change& change) {
        const int x0 = std::max(0, static_cast<int>((u0 - u0_) / per_)), x1 = std::min(edge_ - 1, static_cast<int>((u1 - u0_) / per_)), y0 = std::max(0, static_cast<int>((v0 - v0_) / per_)), y1 = std::min(edge_ - 1, static_cast<int>((v1 - v0_) / per_));
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                change(at(x, y), u_of(x), v_of(y));
            }
        }
    }
    // Everything nearer to the line from a to b than this. Both in metres along the two streets.
    template <typename Change>
    void segment(Point a, Point b, double reach, const Change& change) {
        const Point way = b - a;
        const double square = dot(way, way);
        over(std::min(a.x, b.x) - reach, std::max(a.x, b.x) + reach, std::min(a.z, b.z) - reach, std::max(a.z, b.z) + reach, [&](Texel& t, double u, double v) {
            const Point d = Point{u, v} - a;
            const double part = square > 0 ? dot(d, way) / square : 0;
            if (part < 0 || part > 1) {
                return;
            }
            if (const double away = length(d - way * part); away < reach) {
                change(t, u, v, away);
            }
        });
    }
    // Beside a line on the map, `aside` to its right.
    template <typename Change>
    void along(const Line& line, double aside, double reach, const Change& change) {
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            const Point off = right_of(unit(line[i + 1] - line[i])) * aside, a = line[i] + off, b = line[i + 1] + off;
            segment({dot(a, kAlongFlinders), dot(a, kAlongSwanston)}, {dot(b, kAlongFlinders), dot(b, kAlongSwanston)}, reach, change);
        }
    }
    // Each square of a net over the city that reaches into this tile, and so many round it.
    void cells(double wide, int more, const std::function<void(int, int)>& each) const {
        for (int j = static_cast<int>(std::floor(v0_ / wide)) - more; j <= static_cast<int>(std::floor((v0_ + kTileWide) / wide)) + more; ++j) {
            for (int i = static_cast<int>(std::floor(u0_ / wide)) - more; i <= static_cast<int>(std::floor((u0_ + kTileWide) / wide)) + more; ++i) {
                each(i, j);
            }
        }
    }

    const Land& land_;
    const Papers& from_;
    int edge_;
    double per_, u0_ = 0, v0_ = 0;
    std::vector<Texel> all_;
};

int edge_of(int tile) {
    constexpr Point kCrossing{-10, -8};  // along the two streets: what the best views look at
    const Point corner = corner_of_tile(tile), middle{corner.x + kTileWide / 2, corner.z + kTileWide / 2};
    const double away = length(middle - kCrossing);
    return away < 24 ? 4096 : away < 72 ? 2048 : away < 105 ? 1024 : 0;
}

}  // namespace

bool is_painted(int tile) { return edge_of(tile) > 0; }

std::vector<GroundPicture> paint_ground(const Land& land, const Scans& scans) {
    const std::array<const Scan*, 5> wanted{scans.find("asphalt_pit_lane"), scans.find("tarred_gravel"), scans.find("concrete_floor_worn_001"), scans.find("damaged_concrete_floor"), scans.find("granite_tile")};
    if (std::ranges::contains(wanted, nullptr)) {
        return {};
    }
    std::map<int, Papers> papers;
    std::vector<int> tiles;
    for (int tile = 0; tile < kTilesAcross * kTilesDown; ++tile) {
        if (const int edge = edge_of(tile); edge > 0) {
            tiles.push_back(tile);
            if (!papers.contains(edge)) {
                const auto fit = [&](const Scan* s) { return smaller(*s, std::clamp(static_cast<int>(static_cast<double>(s->metres) / kTileWide * edge * 1.3), 32, s->edge)); };
                papers.emplace(edge, Papers{fit(wanted[0]), fit(wanted[1]), fit(wanted[2]), fit(wanted[3]), fit(wanted[4])});
            }
        }
    }
    const std::vector<PaintedLine> lines = painted_lines(land);
    const std::vector<ShaftCover> covers = covers_in(land);
    std::vector<GroundPicture> out(tiles.size());
    std::atomic<std::size_t> next = 0;
    {
        constexpr std::size_t kThreads = 6;
        std::vector<std::jthread> threads;
        threads.reserve(kThreads);
        for (std::size_t t = 0; t < kThreads; ++t) {
            threads.emplace_back([&] {
                for (std::size_t i = next++; i < tiles.size(); i = next++) {
                    const int edge = edge_of(tiles[i]);
                    Canvas canvas(land, papers.at(edge), tiles[i], edge);
                    canvas.lay_base(), canvas.wear(), canvas.mend(), canvas.crumble(), canvas.crack(), canvas.rails(), canvas.round_covers(covers), canvas.lines(lines), canvas.stain();
                    out[i] = canvas.done(tiles[i]);
                }
            });
        }
    }
    return out;
}

}  // namespace street
