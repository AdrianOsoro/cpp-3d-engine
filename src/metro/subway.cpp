#include "metro/subway.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include "country/train.hpp"
#include "metro/layout.hpp"

namespace metro {

namespace {

using Frame = ::Plot;

constexpr int kStreet = 256;                        // both boulevards run along the middle of the city
constexpr std::array<int, 2> kDepth{17, 27};        // from the pavement down to the ballast; the second line runs below the first
constexpr std::array<std::array<int, 4>, 2> kStops{{{36, 160, 288, 476}, {36, 224, 352, 476}}};
constexpr int kTunnel = 6;                          // its walls, to each side of the middle
constexpr int kTunnelTop = 8;
constexpr int kHall = 13;                           // the walls behind the platforms
constexpr int kMezzanine = 9;                       // from the pavement down to the ticket hall's floor
constexpr int kHeadroom = 4;                        // of the ticket hall
constexpr int kMezzanineHalf = 24, kMezzanineSide = 15;
constexpr int kEnd = 6;                             // solid ground left between a tunnel's end and the border
constexpr int kSteps = kMezzanine;                  // up to the street
constexpr int kStairFirst = 17, kStairLast = 18;    // the street stairs' columns; their wall stands just behind the pavement
constexpr int kBoulevardHalf = 15, kStreetHalf = 6; // with their pavements
constexpr int kStreetEvery = 64;

struct Colours {
    std::string_view line, tile;
};
constexpr std::array<Colours, 2> kColours{Colours{"red", "white"}, Colours{"blue", "light_gray"}};

int train_stop(const CitySite& site, int line) { return ((site.region_x / 2 + site.region_z) + 2 * line) & 3; }

class Subway {
public:
    Subway(World& world, const CitySite& site, std::uint64_t seed) : w_(world), site_(site), seed_(hash_at(stream_seed(seed, "subway"), site.region_x, 0, site.region_z)), bays_(parking_bays(site, seed)) {
        lining_ = w_.mix({{"smooth_stone", 3}, {"light_gray_concrete", 3}, {"andesite", 1}});
        floor_ = w_.mix({{"polished_andesite", 3}, {"polished_diorite", 2}});
        ballast_ = w_.mix({{"andesite", 3}, {"gravel", 2}, {"tuff", 2}});
        ceiling_ = w_.mix({{"white_concrete", 1}});
    }

    std::vector<SubwayDoor> build() {
        // Solid walls come first everywhere, then the space inside them, so that rooms which meet open into each other.
        for (const bool dig : {false, true}) {
            for (int line = 0; line < 2; ++line) {
                shape(line, dig);
            }
        }
        for (int line = 0; line < 2; ++line) {
            fit_tunnel(line);
            for (int stop = 0; stop < 4; ++stop) {
                fit_platforms(line, stop);
            }
        }
        for (int line = 0; line < 2; ++line) {
            for (int stop = 0; stop < 4; ++stop) {
                stairs_down(line, stop);
                fit_mezzanine(line, stop);
                street_stairs(line, stop);
            }
        }
        return doors_;
    }

private:
    // u counts along the line, v to its right, h from its ballast.
    Frame frame(int line) const {
        const bool south = line == 0;
        return {w_, w_.x0() + (south ? kStreet : 0), site_.ground - depth(line), w_.z0() + (south ? 0 : kStreet), south ? Dir::south : Dir::east};
    }
    static int depth(int line) { return kDepth[static_cast<std::size_t>(line)]; }
    static int stop_at(int line, int stop) { return kStops[static_cast<std::size_t>(line)][static_cast<std::size_t>(stop)]; }
    static const Colours& colours(int line) { return kColours[static_cast<std::size_t>(line)]; }
    static int mezzanine(int line) { return depth(line) - kMezzanine; }

    void space(const Frame& f, bool dig, int u0, int h0, int v0, int u1, int h1, int v1) const {
        if (dig) {
            f.box(u0, h0, v0, u1, h1, v1, air);
        } else {
            f.box(u0 - 1, h0 - 1, v0 - 1, u1 + 1, h1 + 1, v1 + 1, lining_);
        }
    }

    void shape(int line, bool dig) const {
        const Frame f = frame(line);
        space(f, dig, kEnd + 1, 1, -kTunnel + 1, region_size - kEnd - 2, kTunnelTop - 1, kTunnel - 1);
        for (int stop = 0; stop < 4; ++stop) {
            const int c = stop_at(line, stop), m = mezzanine(line);
            space(f, dig, c - kSubwayPlatform, 1, -kHall + 1, c + kSubwayPlatform, kTunnelTop - 1, kHall - 1);
            const auto [a, b] = hall_ends(line, stop);
            space(f, dig, a, m + 1, -kMezzanineSide, b, m + kHeadroom, kMezzanineSide);
        }
    }

    // The ticket hall, cut short where the city's edge is near.
    static std::pair<int, int> hall_ends(int line, int stop) {
        const int c = stop_at(line, stop);
        return {std::max(kEnd + 2, c - kMezzanineHalf), std::min(region_size - kEnd - 3, c + kMezzanineHalf)};
    }

    bool in_station(int line, int u) const {
        return std::ranges::any_of(kStops[static_cast<std::size_t>(line)], [&](int c) { return std::abs(u - c) <= kSubwayPlatform + 1; });
    }

    void fit_tunnel(int line) const {
        const Frame f = frame(line);
        const int first = kEnd + 1, last = region_size - kEnd - 2;
        f.box(first, 0, -kTunnel + 1, last, 0, kTunnel - 1, ballast_);
        for (const int track : {-kSubwayTrack, kSubwayTrack}) {
            lay_track(f, first, last, track, ballast_, "smooth_stone");
            buffer_stop(f, first + 1, track);
            buffer_stop(f.at(last - 1, 0, 0, Way::back), 0, -track);
        }
        for (int u = first; u <= last; ++u) {
            if (in_station(line, u)) {
                continue;
            }
            for (const int side : {-1, 1}) {
                const int v = side * (kTunnel - 1);
                // Rounded shoulders, a cable along the wall, and a lamp now and then.
                f.put(u, kTunnelTop - 1, v, f.facing("andesite_stairs", side > 0 ? Way::right : Way::left, "half=top"));
                if (u % 12 == 6) {
                    f.put(u, 5, side * kTunnel, "sea_lantern");
                } else if (u % 12 == 0) {
                    f.box(u, 1, side * kTunnel, u, kTunnelTop - 1, side * kTunnel, "polished_andesite");
                }
            }
            if (u % 40 == 20) {
                // A signal between the tracks.
                f.box(u, 1, 0, u, 2, 0, "polished_deepslate_wall");
                f.put(u, 3, 0, "black_concrete");
                f.put(u, 4, 0, u % 80 == 20 ? "lime_concrete" : "red_concrete");
            }
        }
    }

    void fit_platforms(int line, int stop) const {
        const Frame f = frame(line);
        const int c = stop_at(line, stop), a = c - kSubwayPlatform, b = c + kSubwayPlatform;
        const std::string stripe = std::string(colours(line).line) + "_concrete", tile = std::string(colours(line).tile) + "_concrete";
        for (int u = a; u <= b; ++u) {
            for (const int side : {-1, 1}) {
                for (int out = kSubwayTrack + kPlatformEdge; out < kHall; ++out) {
                    const int v = side * out;
                    f.put(u, 0, v, lining_);
                    f.put(u, 1, v, "smooth_stone");
                    f.put(u, 2, v, out == 6 ? Mix(w_.id("white_concrete")) : out == 7 ? Mix(w_.id("yellow_concrete")) : floor_);
                }
                // Tiled walls with the line's colour, broken by piers.
                const int wall = side * kHall;
                const bool pier = (u - a) % 8 == 0;
                for (int h = 3; h < kTunnelTop; ++h) {
                    f.put(u, h, wall, pier ? "polished_andesite" : h == 6 ? stripe : h == 3 ? std::string("gray_concrete") : tile);
                }
                if ((u - a) % 8 == 4) {
                    // The station's sign: a white disc in the band, between posters.
                    f.put(u, 5, wall, "white_concrete");
                    f.put(u, 6, wall, "white_concrete");
                    f.put(u, 7, wall, stripe);
                }
                if ((u - a) % 16 == 2 || (u - a) % 16 == 14) {
                    static constexpr std::array kPosters{"orange_glazed_terracotta", "cyan_glazed_terracotta", "lime_glazed_terracotta", "magenta_glazed_terracotta"};
                    const auto pick = static_cast<std::size_t>(hash_at(seed_, u, line, side) % kPosters.size());
                    for (int h = 4; h <= 5; ++h) {
                        f.put(u, h, wall, f.facing(kPosters[pick], side > 0 ? Way::left : Way::right));
                    }
                }
                f.put(u, kTunnelTop, side * 9, u % 3 == 0 ? "sea_lantern" : "white_concrete");
                f.put(u, kTunnelTop - 1, side * (kHall - 1), f.facing("smooth_quartz_stairs", side > 0 ? Way::right : Way::left, "half=top"));
            }
            if ((u - a) % 7 == 0) {
                f.box(u, 1, 0, u, kTunnelTop - 1, 0, "polished_andesite");
                f.put(u, 6, 0, stripe);
            }
            f.put(u, kTunnelTop, 0, (u - a) % 7 == 3 ? "sea_lantern" : "smooth_stone");
        }
        // End walls beside the tracks.
        for (const int u : {a - 1, b + 1}) {
            for (const int side : {-1, 1}) {
                for (int h = 1; h < kTunnelTop; ++h) {
                    f.box(u, h, std::min(side * kTunnel, side * kHall), u, h, std::max(side * kTunnel, side * kHall), h == 6 ? stripe : tile);
                }
            }
        }
        for (const int side : {-1, 1}) {
            for (const int u : {c - 24, c + 24}) {
                platform_bench(f.at(u, 2, side * 12, side > 0 ? Way::left : Way::right));
            }
            f.put(c - 21, 3, side * 12, "cauldron");
            f.put(c + 21, 3, side * 12, f.facing("red_concrete_stairs", side > 0 ? Way::right : Way::left, "half=bottom"));
            f.put(c + 21, 3, side * 12, "red_concrete");  // a drinks machine
            f.put(c + 21, 4, side * 12, "red_stained_glass");
        }
        if (stop == train_stop(site_, line)) {
            standing_train(f.at(c - train_length(TrainKind::metro, 3) / 2, 0, -kSubwayTrack), TrainKind::metro, 3, static_cast<std::uint64_t>(line));
        }
    }

    static void platform_bench(const Frame& f) {
        for (int v = -1; v <= 1; ++v) {
            f.put(0, 1, v, f.facing("smooth_quartz_stairs", Way::back, "half=bottom"));
        }
    }

    // From the ticket hall to each platform, two flights that face each other.
    void stairs_down(int line, int stop) const {
        const Frame f = frame(line);
        const int c = stop_at(line, stop), m = mezzanine(line), steps = m - kTrainFloor;
        constexpr int kLanding = 3;  // from the middle of the station to the top of the stairs
        const BlockId lamp = w_.id("sea_lantern");
        for (const int side : {-1, 1}) {
            for (const int way : {-1, 1}) {
                const Frame s = f.at(c + way * kLanding, 0, 0, way > 0 ? Way::ahead : Way::back);  // looking away from the middle, down the stairs
                const int turned = side * way;                                                   // the platform's side as seen from there
                for (int i = 0; i < steps; ++i) {
                    const int top = m - i;
                    for (int out = 9; out <= 11; ++out) {
                        const int v = turned * out;
                        s.put(i, top, v, s.facing("polished_andesite_stairs", Way::back, "half=bottom"));
                        for (int h = std::max(kTrainFloor + 1, top - 2); h < top; ++h) {
                            s.put(i, h, v, "polished_andesite");
                        }
                        for (int h = top + 1; h <= std::min(top + 4, m + kHeadroom); ++h) {
                            s.put(i, h, v, air);
                        }
                    }
                    // Walls and handrails where the stairs run through the ground between the two levels.
                    for (const int out : {8, 12}) {
                        const int v = turned * out;
                        for (int h = std::max(top - 1, kTunnelTop); h <= std::min(top + 4, m); ++h) {
                            s.put(i, h, v, h == top + 2 && i % 4 == 2 && h < m ? Mix(lamp) : lining_);
                        }
                        if (top < kTunnelTop && out == 8) {
                            s.put(i, top + 1, v, "iron_bars");
                            for (int h = kTrainFloor + 1; h <= top; ++h) {
                                s.put(i, h, v, "smooth_stone");
                            }
                        }
                    }
                }
                // A railing round the opening in the ticket hall's floor.
                int open = 0;
                while (open < steps && m - open + 4 > m) {
                    ++open;
                }
                for (int i = 0; i < std::min(open, steps); ++i) {
                    for (const int out : {8, 12}) {
                        s.put(i, m + 1, turned * out, "iron_bars");
                    }
                }
                for (int out = 8; out <= 12; ++out) {
                    s.put(std::min(open, steps), m + 1, turned * out, "iron_bars");
                    s.put(std::min(open, steps), m, turned * out, floor_);
                }
            }
        }
    }

    void fit_mezzanine(int line, int stop) const {
        const Frame f = frame(line);
        const int c = stop_at(line, stop), m = mezzanine(line);
        const std::string stripe = std::string(colours(line).line) + "_concrete";
        const auto [a, b] = hall_ends(line, stop);
        const BlockId lining_main = air;
        for (int u = a; u <= b; ++u) {
            for (int v = -kMezzanineSide; v <= kMezzanineSide; ++v) {
                if (f.get(u, m, v) != lining_main && !is_step(f.get(u, m, v))) {
                    f.put(u, m, v, std::abs(v) == 7 ? Mix(w_.id("smooth_stone")) : floor_);
                }
                f.put(u, m + kHeadroom + 1, v, (u - a) % 6 == 3 && std::abs(v) % 6 == 0 ? Mix(w_.id("sea_lantern")) : ceiling_);
            }
            for (const int side : {-1, 1}) {
                for (int h = m + 1; h <= m + kHeadroom; ++h) {
                    const int wall = side * (kMezzanineSide + 1);
                    if (f.get(u, h, wall) != air) {
                        f.put(u, h, wall, h == m + 3 ? stripe : (u - a) % 8 == 0 ? std::string("polished_andesite") : std::string(colours(line).tile) + "_concrete");
                    }
                }
            }
        }
        // Columns down the middle, a ticket office with machines, a kiosk, and a map of the lines.
        for (int u = a + 4; u <= b - 4; u += 8) {
            if (std::abs(u - c) > 2) {
                f.box(u, m + 1, 0, u, m + kHeadroom, 0, "polished_andesite");
                f.put(u, m + 3, 0, stripe);
            }
        }
        for (const int side : {-1, 1}) {
            for (int v = 3; v <= 6; ++v) {
                f.put(c + side * 17, m + 1, v, v % 2 == 1 ? "iron_block" : "polished_deepslate_wall");  // gates with gaps on both sides of them
            }
        }
        for (int v = -5; v <= -2; ++v) {
            f.put(c, m + 1, v, v % 2 == 0 ? "blue_concrete" : "light_gray_concrete");
            f.put(c, m + 2, v, v % 2 == 0 ? "light_blue_stained_glass" : "light_gray_concrete");
        }
        if (c - kMezzanineHalf >= a) {
            const Frame k = f.at(c - 20, m, -4);
            for (int u = 0; u <= 4; ++u) {
                for (int v = 0; v <= 3; ++v) {
                    const bool rim = u == 0 || u == 4 || v == 0 || v == 3;
                    k.put(u, 1, v, rim ? "spruce_planks" : "air");
                    k.put(u, 3, v, rim ? "stripped_spruce_wood" : "glowstone");
                    if (rim) {
                        k.put(u, 2, v, (u == 0 || u == 4) && (v == 0 || v == 3) ? "spruce_fence" : u % 2 == 0 ? "potted_poppy" : "air");
                    }
                }
            }
            k.put(2, 1, 3, "air");
            k.put(2, 2, 3, "air");
            k.put(1, 1, 1, "bookshelf");
            k.put(3, 1, 1, "barrel[facing=up,open=false]");
        }
    }

    bool is_step(BlockId block) const { return w_.state(block).contains("_stairs"); }

    // Whether the stairs' opening fits here: open ground with nothing but plants and street furniture on it.
    bool is_clear(const Frame& f, int street, int u, int v) const {
        const std::string& ground = w_.state(f.get(u, street, v));
        if (ground.contains("water") || ground == "minecraft:air" || ground.contains("sand") || ground.contains("glass")) {
            return false;
        }
        for (int h = 1; h <= 4; ++h) {
            const std::string& state = w_.state(f.get(u, street + h, v));
            const bool light = state == "minecraft:air" || state.contains("leaves") || state.contains("grass") || state.contains("fern") || state.contains("_fence") ||
                               state.contains("poppy") || state.contains("daisy") || state.contains("tulip") || state.contains("dandelion") || state.contains("bluet") || state.contains("cornflower") || state.contains("allium") || (h == 1 && state.contains("_wall"));
            if (!light) {
                return false;
            }
        }
        return true;
    }

    // Nobody parks on a staircase.
    bool on_bay(const Frame& f, int u, int v) const {
        const double x = f.x(u, v) + 0.5, z = f.z(u, v) + 0.5;
        return std::ranges::any_of(bays_, [&](const ParkingBay& bay) {
            const bool along_x = bay.heading == Dir::east || bay.heading == Dir::west;
            return std::abs(x - bay.x) < (along_x ? bay.length : bay.width) / 2.0 + 1 && std::abs(z - bay.z) < (along_x ? bay.width : bay.length) / 2.0 + 1;
        });
    }

    static bool near_crossing(int u0, int u1) {
        for (int line = kStreetEvery; line <= 448; line += kStreetEvery) {
            const int half = (line == kStreet ? kBoulevardHalf : kStreetHalf) + 2;
            if (u1 >= line - half && u0 <= line + half) {
                return true;
            }
        }
        return false;
    }

    // Most places have their way in at the middle of their block.
    static bool before_entrance(int u0, int u1) {
        constexpr int kRoom = 4;
        for (int line = kStreetEvery; line < 448; line += kStreetEvery) {
            const int first = line + (line == kStreet ? kBoulevardHalf : kStreetHalf), next = line + kStreetEvery, last = next - (next == kStreet ? kBoulevardHalf : kStreetHalf);
            if (u1 >= (first + last) / 2 - kRoom && u0 <= (first + last) / 2 + kRoom) {
                return true;
            }
        }
        return false;
    }

    void street_stairs(int line, int stop) {
        const Frame f = frame(line);
        const int c = stop_at(line, stop), street = depth(line);
        const auto [a, b] = hall_ends(line, stop);
        for (const int side : {-1, 1}) {
            // Every place along the hall and both directions, the ones nearest to the middle first.
            for (int n = 0; n <= 2 * (2 * kMezzanineHalf + 1); ++n) {
                const int way = n % 2 == 0 ? 1 : -1, shift = n / 2;
                const int foot = c + (shift % 2 == 0 ? shift / 2 : -(shift + 1) / 2);
                const int head = foot + way * (kSteps + 1);
                const int low = std::min(foot, head), high = std::max(foot, head);
                if (low - 1 < a || high + 1 > b || near_crossing(low, high) || before_entrance(low, high)) {
                    continue;
                }
                bool free = true;
                for (int u = low; u <= high && free; ++u) {
                    for (int v = kStairFirst - 1; v <= kStairLast + 1 && free; ++v) {
                        free = (u - foot) * way < 3 || (is_clear(f, street, u, side * v) && !on_bay(f, u, side * v));
                    }
                }
                if (free) {
                    street_stair(f.at(foot, street - kMezzanine, 0, way > 0 ? Way::ahead : Way::back), side * way, line);
                    const Frame top = f.at(head, street + 1, side * kStairFirst);
                    doors_.push_back({line, stop, top.x(0, 0), top.y(), top.z(0, 0)});
                    break;
                }
            }
        }
    }

    // The plot stands on the ticket hall's floor in the middle of the line and looks up the stairs.
    void street_stair(const Frame& s, int side, int line) const {
        const std::string sign = std::string(colours(line).line) + "_concrete";
        // The passage through the hall's wall.
        for (int u = -1; u <= 0; ++u) {
            for (int out = kMezzanineSide + 1; out <= kStairLast + 1; ++out) {
                s.put(u, 0, side * out, floor_);
                for (int h = 1; h <= 3; ++h) {
                    s.put(u, h, side * out, out > kStairLast ? lining_ : Mix(air));
                }
                s.put(u, 4, side * out, out == kStairFirst && u == 0 ? Mix(w_.id("sea_lantern")) : lining_);
            }
        }
        for (int h = 0; h <= 4; ++h) {
            for (int out = kMezzanineSide + 1; out <= kStairLast + 1; ++out) {
                s.put(-2, h, side * out, lining_);
            }
        }
        for (int i = 1; i <= kSteps; ++i) {
            for (int out = kStairFirst - 1; out <= kStairLast + 1; ++out) {
                const int v = side * out;
                const bool wall = out < kStairFirst || out > kStairLast;
                if (wall) {
                    for (int h = i - 1; h <= std::min(i + 4, kMezzanine); ++h) {
                        if (out > kStairLast || h > kHeadroom) {
                            s.put(i, h, v, h == i + 2 && i % 4 == 2 && h < kMezzanine - 1 ? Mix(w_.id("sea_lantern")) : lining_);
                        }
                    }
                    continue;
                }
                s.put(i, i - 1, v, lining_);
                s.put(i, i, v, s.facing("polished_andesite_stairs", Way::ahead, "half=bottom"));
                for (int h = i + 1; h <= std::max(i + 3, i >= 5 ? kMezzanine + 4 : 0); ++h) {
                    s.put(i, h, v, air);
                }
                if (i < 5) {
                    s.put(i, i + 4, v, lining_);
                }
            }
        }
        // At street level: a parapet round the opening, a glass roof over it, and a lit sign that can be seen from afar.
        for (int i = 3; i <= kSteps; ++i) {
            for (int out = kStairFirst - 1; out <= kStairLast + 1; ++out) {
                const bool rim = out < kStairFirst || out > kStairLast || i <= 4;
                const int v = side * out;
                for (int h = 1; h <= 4; ++h) {
                    const bool post = (out < kStairFirst || out > kStairLast) && (i == 3 || i == kSteps);
                    s.put(i, kMezzanine + h, v, h == 1 && (rim && (i == 3 || out < kStairFirst || out > kStairLast)) ? "polished_andesite" : h == 4 ? "light_blue_stained_glass" : post ? "iron_bars" : "air");
                }
                if (i == 3 || (i == 4 && !(out < kStairFirst || out > kStairLast))) {
                    s.put(i, kMezzanine, v, "polished_andesite");
                }
            }
        }
        for (int out = kStairFirst - 1; out <= kStairLast + 1; ++out) {
            const int v = side * out;
            for (int h = 1; h <= 4; ++h) {
                s.put(kSteps + 1, kMezzanine + h, v, air);
            }
            s.put(kSteps + 1, kMezzanine, v, "polished_andesite");
        }
        const int post = side * (kStairFirst - 1);
        s.put(kSteps, kMezzanine + 1, post, "polished_andesite");
        s.box(kSteps, kMezzanine + 2, post, kSteps, kMezzanine + 4, post, "iron_bars");
        s.put(kSteps, kMezzanine + 5, post, "white_concrete");
        s.put(kSteps, kMezzanine + 6, post, sign);
        s.put(kSteps, kMezzanine + 7, post, "white_concrete");
        for (const int way : {-1, 1}) {
            s.put(kSteps + way, kMezzanine + 6, post, sign);
        }
        s.put(kSteps, kMezzanine + 8, post, "lantern[hanging=false]");
    }

    World& w_;
    CitySite site_;
    std::uint64_t seed_;
    std::vector<ParkingBay> bays_;
    Mix lining_, floor_, ballast_, ceiling_;
    std::vector<SubwayDoor> doors_;
};

}  // namespace

std::array<SubwayLine, 2> subway_lines(const CitySite& site) {
    const double x0 = site.region_x * region_size, z0 = site.region_z * region_size;
    return {SubwayLine{Dir::south, x0 + kStreet + 0.5, z0, site.ground - kDepth[0], kEnd + 1, region_size - kEnd - 2, kStops[0], train_stop(site, 0)},
            SubwayLine{Dir::east, x0, z0 + kStreet + 0.5, site.ground - kDepth[1], kEnd + 1, region_size - kEnd - 2, kStops[1], train_stop(site, 1)}};
}

std::vector<SubwayDoor> build_subway(World& world, const CitySite& site, std::uint64_t seed) { return Subway(world, site, seed).build(); }

}  // namespace metro
