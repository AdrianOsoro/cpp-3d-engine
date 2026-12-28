#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>

#include "landmarks/landmarks.hpp"
#include "landmarks/shapes.hpp"

// A cross-shaped church facing south. All coordinates below count from the middle of its long axis (a) and from its
// north end (z), with heights above the floor.
namespace {

constexpr int nave_half = 8;
constexpr int aisle_half = 14;
constexpr int transept_half = 22;
constexpr int bay = 7;
constexpr int low_wall = 13;
constexpr int high_wall = 30;

class Cathedral {
public:
    Cathedral(World& world, const CityPlan& plan)
        : w_(world), cx_((plan.cathedral.x0 + plan.cathedral.x1) / 2), north_(plan.cathedral.z0), south_(plan.cathedral.z1), y_(plan.cathedral_y) {
        apse_z_ = north_ + 15;
        crossing_ = north_ + 33;
        wall_ = w_.mix({{"calcite", 5}, {"polished_diorite", 3}, {"diorite", 2}, {"smooth_quartz", 1}});
        base_ = w_.mix({{"stone_bricks", 4}, {"polished_andesite", 2}, {"andesite", 1}});
        pier_ = w_.mix({{"smooth_quartz", 2}, {"quartz_bricks", 3}, {"calcite", 1}});
        roof_ = w_.mix({{"deepslate_tiles", 6}, {"cracked_deepslate_tiles", 1}, {"deepslate_bricks", 1}});
        spire_ = w_.mix({{"oxidized_cut_copper", 4}, {"oxidized_copper", 2}, {"waxed_weathered_cut_copper", 1}});
    }

    void build() {
        clear();
        walls();
        arcades();
        roofs();
        vaults();
        front();
        for (const int side : {-1, 1}) {
            tower(side);
        }
        crossing_spire();
        flying_buttresses();
        furnish();
        crypt();
    }

private:
    void put(int a, int h, int z, BlockId block) { w_.set(cx_ + a, y_ + h, z, block); }
    void put(int a, int h, int z, const Mix& mix) { w_.set(cx_ + a, y_ + h, z, mix.at(cx_ + a, y_ + h, z)); }
    void put(int a, int h, int z, std::string_view state) { put(a, h, z, w_.id(state)); }
    BlockId get(int a, int h, int z) const { return w_.get(cx_ + a, y_ + h, z); }

    bool in_transept(int a, int z) const { return std::abs(a) <= transept_half && std::abs(z - crossing_) <= nave_half; }
    bool low(int a, int z) const {
        return (std::abs(a) <= aisle_half && z >= apse_z_ && z <= south_ - 1) || in_transept(a, z) ||
               (z < apse_z_ && std::hypot(a, z - apse_z_) <= aisle_half + 0.4);
    }
    bool high(int a, int z) const {
        return (std::abs(a) <= nave_half && z >= apse_z_ && z <= south_ - 1) || in_transept(a, z) ||
               (z < apse_z_ && std::hypot(a, z - apse_z_) <= nave_half + 0.4);
    }
    template <typename Inside>
    static bool on_edge(Inside inside, int a, int z) {
        if (!inside(a, z)) {
            return false;
        }
        for (int i = -1; i <= 1; ++i) {
            for (int k = -1; k <= 1; ++k) {
                if (!inside(a + i, z + k)) {
                    return true;
                }
            }
        }
        return false;
    }

    void clear() {
        const BlockId light = w_.id("polished_diorite"), dark = w_.id("polished_blackstone"), mid = w_.id("polished_andesite");
        for (int z = north_ - 2; z <= south_ + 1; ++z) {
            for (int a = -transept_half - 1; a <= transept_half + 1; ++a) {
                for (int h = 1; h <= 95; ++h) {
                    put(a, h, z, air);
                }
                if (low(a, z)) {
                    put(a, 0, z, std::abs(a) <= 1 ? mid : ((a + 60) / 2 + z / 2) % 2 == 0 ? light : dark);
                } else {
                    put(a, 0, z, base_);
                }
            }
        }
    }

    std::string glass(int seed, int h) const {
        static constexpr std::array sets{std::array{"blue", "light_blue", "cyan", "white"}, std::array{"red", "orange", "yellow", "white"},
                                         std::array{"purple", "magenta", "pink", "light_blue"}, std::array{"green", "lime", "yellow", "cyan"}};
        const auto& set = sets[static_cast<std::size_t>(seed & 3)];
        return std::string(set[static_cast<std::size_t>((h * 2 + seed) % 4)]) + "_stained_glass_pane";
    }

    // A pointed window three wide. `i` is the position across it, -1 to 1.
    bool lancet(int i, int h, int from, int to) const { return std::abs(i) <= 1 && h >= from && h <= to - std::abs(i) * 2; }

    void walls() {
        const auto is_low = [this](int a, int z) { return low(a, z); };
        const auto is_high = [this](int a, int z) { return high(a, z); };
        for (int z = north_ - 1; z < south_; ++z) {
            for (int a = -transept_half; a <= transept_half; ++a) {
                const bool outer = on_edge(is_low, a, z);
                const bool upper = on_edge(is_high, a, z);
                if (!outer && !upper) {
                    continue;
                }
                // Where along the wall we are, so windows sit in the middle of each bay.
                int along = 0, number = 0;
                if (z < apse_z_ - 1) {
                    const double radius = outer && !upper ? aisle_half : nave_half;
                    const double angle = std::atan2(a, apse_z_ - z);
                    const double part = angle / (std::numbers::pi / 7);
                    number = static_cast<int>(std::lround(part)) + 9;
                    along = static_cast<int>(std::lround((part - std::round(part)) * radius * std::numbers::pi / 7));
                } else if (std::abs(a) == aisle_half || std::abs(a) == nave_half) {
                    number = (z - apse_z_) / bay;
                    along = (z - apse_z_) % bay - bay / 2;
                } else if (std::abs(z - crossing_) == nave_half) {
                    number = std::abs(a);
                    along = std::abs(a) - (aisle_half + transept_half) / 2 - 1;
                } else {
                    along = 9;
                }
                if (outer) {
                    for (int h = 1; h <= (upper ? high_wall : low_wall); ++h) {
                        if (h <= 2) {
                            put(a, h, z, base_);
                        } else if (lancet(along, h, 4, 11) || (upper && lancet(along, h, 16, 27))) {
                            put(a, h, z, glass(number, h));
                        } else {
                            put(a, h, z, wall_);
                        }
                    }
                } else {
                    for (int h = low_wall; h <= high_wall; ++h) {
                        put(a, h, z, lancet(along, h, 18, 27) ? Mix(w_.id(glass(number + 1, h))) : wall_);
                    }
                }
                // Cornices.
                for (const Dir d : all_dirs) {
                    const int na = a + dx(d), nz = z + dz(d);
                    if (upper && !high(na, nz)) {
                        w_.set_if_air(cx_ + na, y_ + high_wall, nz, w_.id(stairs("quartz", opposite(d), true)));
                    }
                    if (outer && !low(na, nz)) {
                        w_.set_if_air(cx_ + na, y_ + 3, nz, w_.id("stone_brick_slab[type=bottom]"));
                        w_.set_if_air(cx_ + na, y_ + 2, nz, base_.at(na, 2, nz));
                        w_.set_if_air(cx_ + na, y_ + 1, nz, base_.at(na, 1, nz));
                        w_.set_if_air(cx_ + na, y_ + low_wall, nz, w_.id(stairs("quartz", opposite(d), true)));
                        if (std::abs(along) >= 3) {
                            // A slim shaft between the bays, from the plinth to the cornice.
                            for (int h = 4; h < low_wall; ++h) {
                                w_.set_if_air(cx_ + na, y_ + h, nz, w_.id("diorite_wall"));
                            }
                        }
                    }
                }
            }
        }
        // Brackets under the overhanging ends of the transept roof.
        for (int k = -nave_half + 2; k < nave_half; k += 3) {
            for (const int side : {-1, 1}) {
                put(side * (transept_half + 1), high_wall + 1, crossing_ + k, "diorite_wall");
            }
        }
        // Great round windows in the ends of the transept.
        for (const int side : {-1, 1}) {
            round_window([&](int across, int up, BlockId block) { put(side * transept_half, 19 + up, crossing_ + across, block); }, 5);
        }
    }

    // Petals and rings of coloured glass inside a stone frame.
    template <typename Place>
    void round_window(Place place, int radius) {
        for (int up = -radius - 1; up <= radius + 1; ++up) {
            for (int across = -radius - 1; across <= radius + 1; ++across) {
                const double d = std::hypot(across, up);
                if (d > radius + 0.9) {
                    continue;
                }
                const double angle = std::atan2(up, across) / (2 * std::numbers::pi) * 8 + 8;
                const double petal = std::abs(angle - std::round(angle));
                BlockId block = 0;
                if (d > radius - 0.1) {
                    block = w_.id("chiseled_quartz_block");
                } else if (d < 0.6) {
                    block = w_.id("yellow_stained_glass");
                } else if (d < 1.9) {
                    block = w_.id("red_stained_glass");
                } else if (petal < 0.13 && d > 2) {
                    block = w_.id("quartz_block");
                } else if (d > radius - 1.5) {
                    block = w_.id(static_cast<int>(angle * 2) % 2 == 0 ? "purple_stained_glass" : "red_stained_glass");
                } else {
                    block = w_.id(static_cast<int>(angle) % 2 == 0 ? "blue_stained_glass" : "light_blue_stained_glass");
                }
                place(across, up, block);
            }
        }
    }

    void arcades() {
        const BlockId shaft = w_.id("quartz_pillar[axis=y]");
        for (int z = apse_z_; z < south_ - 12; ++z) {
            if (std::abs(z - crossing_) < nave_half) {
                continue;
            }
            const int along = (z - apse_z_) % bay;
            for (const int side : {-1, 1}) {
                if (along == 0) {
                    for (int h = 1; h <= high_wall - 9; ++h) {
                        put(side * nave_half, h, z, shaft);
                        if (h == 1 || h == 9) {
                            for (const Dir d : all_dirs) {
                                w_.set_if_air(cx_ + side * nave_half + dx(d), y_ + h, z + dz(d), w_.id(stairs("quartz", opposite(d), h == 9)));
                            }
                        }
                        // A slim shaft runs on up to carry the vault.
                        if (h > low_wall) {
                            put(side * (nave_half - 1), h, z, "diorite_wall");
                        }
                    }
                } else {
                    // Pointed arches between the piers.
                    const int from_pier = std::min(along, bay - along);
                    for (int h = 9 + from_pier; h < low_wall; ++h) {
                        put(side * nave_half, h, z, pier_);
                    }
                }
            }
        }
        // Round the choir.
        for (int i = -3; i <= 3; ++i) {
            const double angle = i * std::numbers::pi / 7;
            const int a = static_cast<int>(std::lround(std::sin(angle) * nave_half));
            const int z = apse_z_ - static_cast<int>(std::lround(std::cos(angle) * nave_half));
            for (int h = 1; h < low_wall; ++h) {
                put(a, h, z, shaft);
            }
        }
        // Four great piers carry the crossing.
        for (const int sa : {-1, 1}) {
            for (const int sz : {-1, 1}) {
                for (int i = 0; i <= 1; ++i) {
                    for (int k = 0; k <= 1; ++k) {
                        for (int h = 1; h <= high_wall; ++h) {
                            put(sa * (nave_half + i), h, crossing_ + sz * (nave_half + k), pier_);
                        }
                    }
                }
            }
        }
    }

    // Height of the main roof over this spot, or -1.
    int roof_at(int a, int z) const {
        const auto pitch = [](int t) { return high_wall + t + t / 2; };
        int best = -1;
        if (std::abs(a) <= nave_half + 1 && z >= apse_z_ && z < south_) {
            best = std::max(best, pitch(nave_half + 1 - std::abs(a)));
        }
        if (std::abs(z - crossing_) <= nave_half + 1 && std::abs(a) <= transept_half + 1) {
            best = std::max(best, pitch(nave_half + 1 - std::abs(z - crossing_)));
        }
        if (z < apse_z_) {
            const double d = std::hypot(a, z - apse_z_);
            if (d <= nave_half + 1.4) {
                best = std::max(best, pitch(static_cast<int>(nave_half + 1.4 - d)));
            }
        }
        return best;
    }

    void roofs() {
        for (int z = north_ - 2; z < south_; ++z) {
            for (int a = -transept_half - 1; a <= transept_half + 1; ++a) {
                const int top = roof_at(a, z);
                if (top >= 0) {
                    int lowest = top;
                    Dir up = Dir::north;
                    for (const Dir d : all_dirs) {
                        const int other = roof_at(a + dx(d), z + dz(d));
                        lowest = std::min(lowest, other < 0 ? top - 1 : other);
                        if (other > top) {
                            up = d;
                        }
                    }
                    for (int h = std::max(lowest, high_wall); h < top; ++h) {
                        put(a, h, z, roof_);
                    }
                    const bool ridge = std::ranges::none_of(all_dirs, [&](Dir d) { return roof_at(a + dx(d), z + dz(d)) > top; });
                    if (ridge) {
                        put(a, top, z, roof_);
                        put(a, top + 1, z, (a + z) % 2 == 0 ? "iron_bars" : "deepslate_tile_wall");
                    } else {
                        put(a, top, z, stairs("deepslate_tile", up));
                    }
                    // Gable ends of the transept and the front.
                    if (std::abs(a) == transept_half && std::abs(z - crossing_) <= nave_half) {
                        for (int h = high_wall; h < top; ++h) {
                            put(a, h, z, wall_);
                        }
                    }
                }
                // Lean-to roofs over the aisles.
                if (low(a, z) && !high(a, z)) {
                    const double out = z < apse_z_ ? std::hypot(a, z - apse_z_) : std::abs(a);
                    const double rise = low_wall + 1 + (aisle_half - out) * 0.5;
                    const int h = static_cast<int>(rise);
                    if (get(a, h, z) == air || h > low_wall) {
                        put(a, low_wall, z, get(a, low_wall, z) == air ? pier_ : wall_);
                        for (int k = low_wall + 1; k < h; ++k) {
                            put(a, k, z, roof_);
                        }
                        put(a, h, z, rise - h >= 0.5 ? "deepslate_tile_slab[type=double]" : "deepslate_tile_slab[type=bottom]");
                        if (out < nave_half + 1.6) {
                            // Lead flashing where the slates meet the nave.
                            put(a, h + (rise - h >= 0.5 ? 1 : 0), z, rise - h >= 0.5 ? "deepslate_tile_wall" : "deepslate_tile_slab[type=double]");
                            put(a, h + 1, z, "deepslate_tile_wall");
                        }
                    }
                }
            }
        }
    }

    void vaults() {
        const Mix web = w_.mix({{"calcite", 3}, {"white_concrete", 2}});
        const BlockId rib = w_.id("polished_andesite");
        const BlockId boss = w_.id("gold_block");
        for (int z = north_; z < south_ - 1; ++z) {
            for (int a = -transept_half + 1; a < transept_half; ++a) {
                if (!high(a, z) || on_edge([this](int i, int k) { return high(i, k); }, a, z)) {
                    continue;
                }
                const bool cross = std::abs(z - crossing_) < nave_half && std::abs(a) < nave_half;
                if (cross) {
                    continue;  // open up into the lantern tower
                }
                const bool arm = std::abs(a) > nave_half;
                const double out = arm ? std::abs(z - crossing_) : z < apse_z_ ? std::hypot(a, z - apse_z_) : std::abs(a);
                const int along = arm ? std::abs(a) - nave_half : z - apse_z_ + 700;
                const int h = high_wall - 1 - static_cast<int>(out * out * 0.13);
                const int phase = along % bay;
                const bool ribbed = phase == 0 || std::abs(std::abs(phase - 3.5) - (3.5 - out * 3.5 / nave_half)) < 0.6;
                for (int k = h; k < high_wall; ++k) {
                    put(a, k, z, web);
                }
                if (ribbed) {
                    put(a, h, z, rib);
                }
                if (out == 0 && phase == 0) {
                    put(a, h, z, boss);
                    put(a, h - 1, z, "iron_chain[axis=y]");
                    put(a, h - 2, z, "iron_chain[axis=y]");
                    put(a, h - 3, z, "iron_chain[axis=y]");
                    put(a, h - 4, z, "glowstone");
                    for (const Dir d : all_dirs) {
                        put(a + dx(d), h - 4, z + dz(d), "iron_bars");
                        put(a + dx(d), h - 5, z + dz(d), "lantern[hanging=true]");
                    }
                }
            }
        }
    }

    void front() {
        const int z = south_ - 1;
        for (int a = -nave_half; a <= nave_half; ++a) {
            const int top = roof_at(a, z);
            for (int h = 1; h <= top; ++h) {
                put(a, h, z, h < 3 ? base_ : wall_);
                put(a, h, z - 1, h < 3 ? base_ : wall_);
            }
            if (std::abs(a) <= nave_half) {
                put(a, top + 1, z, stairs("quartz", a < 0 ? Dir::east : Dir::west));
            }
        }
        for (int h = 0; h < 4; ++h) {
            put(0, roof_at(0, z) + 1 + h, z, h == 2 ? "chiseled_quartz_block" : "diorite_wall");
        }
        put(-1, roof_at(0, z) + 3, z, "diorite_wall");
        put(1, roof_at(0, z) + 3, z, "diorite_wall");
        round_window([&](int across, int up, BlockId block) {
            put(across, 22 + up, z, block);
            put(across, 22 + up, z - 1, std::hypot(across, up) < 5.9 ? air : pier_.at(across, up, 0));
        }, 6);
        // A course above it, and a small round window in the gable.
        for (int a = -nave_half; a <= nave_half; ++a) {
            w_.set_if_air(cx_ + a, y_ + 31, z + 1, w_.id(stairs("quartz", Dir::north, true)));
        }
        for (int across = -2; across <= 2; ++across) {
            for (int up = -2; up <= 2; ++up) {
                const double d = std::hypot(across, up);
                if (d < 2.5) {
                    put(across, 35 + up, z, d < 0.5 ? "yellow_stained_glass" : d < 1.5 ? "blue_stained_glass" : "chiseled_quartz_block");
                }
            }
        }
        for (const int a : {-5, 5}) {
            for (int h = 32; h <= 34; ++h) {
                put(a, h, z + 1, h == 34 ? stairs("quartz", Dir::north) : "quartz_pillar[axis=y]");
            }
        }
        // A band of statues in niches under it.
        for (int a = -6; a <= 6; a += 2) {
            for (int h = 11; h <= 13; ++h) {
                put(a, h, z, h == 13 ? Mix(w_.id(stairs("quartz", Dir::north, true))) : air);
            }
            put(a, 11, z, "chiseled_tuff_bricks");
            put(a, 12, z, "diorite_wall");
        }
        // The great door, stepping inwards through three arches.
        for (int step = 0; step < 3; ++step) {
            const int half = 4 - step;
            const int out = z + 1 - step;
            for (int a = -half - 1; a <= half + 1; ++a) {
                const int arch = 9 - step - std::abs(a) * std::abs(a) / (half + 2);
                for (int h = 1; h <= 10 - step; ++h) {
                    if (std::abs(a) <= half && h <= arch) {
                        put(a, h, out, air);
                    } else if (out > z || h > arch) {
                        put(a, h, out, std::abs(a) == half + 1 ? Mix(w_.id("quartz_pillar[axis=y]")) : pier_);
                    }
                }
            }
        }
        // Pinnacles along the top of the porch.
        for (int a = -5; a <= 5; a += 2) {
            put(a, 11, z + 1, "diorite_wall");
            if (a % 5 == 0) {
                put(a, 12, z + 1, "diorite_wall");
            }
        }
        for (int a = -2; a <= 2; ++a) {
            for (int h = 1; h <= 9; ++h) {
                put(a, h, z - 1, h <= 7 - std::abs(a) / 2 ? (h > 3 ? Mix(w_.id("dark_oak_fence")) : Mix(air)) : pier_);
                if (h <= 7 - std::abs(a) / 2) {
                    put(a, h, z - 2, air);
                }
            }
        }
        for (const int a : {-1, 0}) {
            for (int h = 1; h <= 2; ++h) {
                put(a, h, z - 1, std::string("dark_oak_door[facing=north,half=") + (h == 1 ? "lower" : "upper") + ",hinge=" + (a < 0 ? "left" : "right") + ",open=true,powered=false]");
            }
            put(a, 3, z - 1, "dark_oak_planks");
        }
        for (const int a : {-2, 1, 2}) {
            for (int h = 1; h <= 3; ++h) {
                put(a, h, z - 1, "dark_oak_planks");
            }
        }
        for (const int a : {-6, 6}) {
            put(a, 5, z + 1, "iron_chain[axis=y]");
            put(a, 6, z + 1, stairs("quartz", Dir::north, true));
            put(a, 4, z + 1, "lantern[hanging=true]");
        }
    }

    void tower(int side) {
        const int a0 = side * 15, z0 = south_ - 7;
        constexpr int half = 6;
        constexpr int top = 54;
        for (int h = 1; h <= top; ++h) {
            for (int z = z0 - half; z <= z0 + half; ++z) {
                for (int i = -half; i <= half; ++i) {
                    const int edge = std::max(std::abs(i), std::abs(z - z0));
                    const int across = std::abs(i) == half ? std::abs(z - z0) : std::abs(i);
                    if (edge < half) {
                        put(a0 + i, h, z, h == top ? pier_ : Mix(air));
                        continue;
                    }
                    const bool corner = across >= half - 1;
                    const bool belfry = h >= 38 && h <= 48 - across && across <= 3 && across != 0;
                    const bool slit = across <= 1 && ((h >= 14 && h <= 20 - across) || (h >= 25 && h <= 32 - across));
                    if (belfry) {
                        put(a0 + i, h, z, h == 38 ? Mix(w_.id("diorite_wall")) : Mix(air));
                    } else if (slit) {
                        put(a0 + i, h, z, glass(side + h / 12, h));
                    } else {
                        put(a0 + i, h, z, corner ? pier_ : h < 4 ? base_ : wall_);
                    }
                }
            }
        }
        // Corner buttresses that thin out as they rise, string courses, and small pinnacles on top.
        for (const int i : {-1, 1}) {
            for (const int k : {-1, 1}) {
                for (int h = 1; h <= top + 5; ++h) {
                    const int a = a0 + i * (half + 1), z = z0 + k * (half + 1);
                    if (h <= 36) {
                        put(a, h, z0 + k * half, h == 36 ? Mix(w_.id(stairs("quartz", i > 0 ? Dir::west : Dir::east))) : pier_);
                        put(a0 + i * half, h, z, h == 36 ? Mix(w_.id(stairs("quartz", k > 0 ? Dir::north : Dir::south))) : pier_);
                    }
                    if (h > top) {
                        put(a0 + i * half, h, z0 + k * half, h > top + 3 ? Mix(w_.id("diorite_wall")) : pier_);
                    }
                }
            }
        }
        for (const int h : {12, 23, 35, 51}) {
            for (int i = -half - 1; i <= half + 1; ++i) {
                for (const Dir d : all_dirs) {
                    const int a = a0 + (dx(d) != 0 ? dx(d) * (half + 1) : i);
                    const int z = z0 + (dz(d) != 0 ? dz(d) * (half + 1) : i);
                    w_.set_if_air(cx_ + a, y_ + h, z, w_.id(stairs("quartz", opposite(d), true)));
                    if (std::abs(i) == 2 && h < 35) {
                        for (int up = h + 1; up < (h == 12 ? 23 : 35); ++up) {
                            w_.set_if_air(cx_ + a, y_ + up, z, w_.id("diorite_wall"));
                        }
                    }
                }
            }
        }
        // The spire.
        for (int h = 0; h <= 26; ++h) {
            const double r = (half + 0.6) * (1 - h / 27.0);
            for (int i = -half; i <= half; ++i) {
                for (int k = -half; k <= half; ++k) {
                    // Between a square and a circle, for eight soft faces.
                    const double d = std::max({static_cast<double>(std::abs(i)), static_cast<double>(std::abs(k)), (std::abs(i) + std::abs(k)) * 0.72});
                    if (d <= r && d > r - 1.7) {
                        put(a0 + i, top + 1 + h, z0 + k, spire_);
                    }
                }
            }
        }
        for (int h = 27; h <= 30; ++h) {
            put(a0, top + h, z0, h == 30 ? "waxed_lightning_rod[facing=up]" : h == 28 ? "gold_block" : "diorite_wall");
        }
        // Inside: a stair to the bells. It starts at the corner after the doors on the nave side, so it is well out of
        // their way at every floor: the way in, the organ loft, and the space above the vaults.
        std::vector<std::pair<int, int>> ring = rectangle_ring(cx_ + a0 - half + 1, z0 - half + 1, cx_ + a0 + half - 1, z0 + half - 1);
        if (side < 0) {
            std::ranges::rotate(ring, ring.begin() + static_cast<std::ptrdiff_t>(ring.size() / 2));
        }
        constexpr std::array landings{12, 21, high_wall - 1, 38};
        for (const int level : landings) {
            for (int i = -half + 2; i <= half - 2; ++i) {
                for (int k = -half + 2; k <= half - 2; ++k) {
                    put(a0 + i, level, z0 + k, "spruce_planks");
                }
            }
        }
        wind_stair(w_, ring, y_, y_ + 38, "polished_diorite_slab");
        for (const int level : landings) {
            floor_round_stair(w_, ring, y_, y_ + 38, y_ + level, w_.id("spruce_planks"));
            if (level < 38) {
                put(a0, level - 1, z0 + 2, "lantern[hanging=true]");
            }
        }
        const int inner = side * (half + 3);  // the tower's wall on the nave side
        for (int h = 1; h <= 2; ++h) {
            put(inner, 12 + h, z0 + 3, air);
            put(inner - side, 12 + h, z0 + 3, air);
            put(inner, high_wall - 1 + h, z0, air);
            put(inner - side, high_wall - 1 + h, z0, air);
        }
        put(inner, high_wall - 1, z0, pier_);
        put(inner - side, high_wall + 2, z0, roof_);
        put(inner - 2 * side, high_wall, z0, air);
        put(inner - 2 * side, high_wall + 1, z0, air);
        // Mouldings along the gutter between tower and roof.
        for (int z = z0 - half + 1; z < z0 + half; z += 2) {
            for (int h = high_wall + 1; h <= high_wall + 3; ++h) {
                if (get(inner - side, h, z) == air) {
                    put(inner - side, h, z, "diorite_wall");
                    break;
                }
            }
        }
        // A ladder from the bells into the spire.
        const Dir off_wall = side > 0 ? Dir::west : Dir::east;
        for (int h = 39; h <= top; ++h) {
            put(a0 + side * (half - 2), h, z0 + 2, std::string("ladder[facing=") + std::string(name_of(off_wall)) + "]");
            put(a0 + side * (half - 1), h, z0 + 2, pier_);
        }
        for (int i = -5; i <= 5; ++i) {
            put(a0 + i, 47, z0, "spruce_log[axis=x]");
            if (std::abs(i) == 2) {
                put(a0 + i, 48, z0, "spruce_fence");
                put(a0 + i, 49, z0, "spruce_fence");
            }
        }
        for (int i = -1; i <= 1; ++i) {
            for (int k = -1; k <= 1; ++k) {
                for (int h = 43; h <= 45; ++h) {
                    if (h == 43 || std::abs(i) + std::abs(k) < 2) {
                        put(a0 + i, h, z0 + k, "gold_block");
                    }
                }
            }
        }
        put(a0, 46, z0, "iron_chain[axis=y]");
        for (int h = 1; h <= 3; ++h) {
            for (int z = z0 - 1; z <= z0 + 1; ++z) {
                put(a0 - side * half, h, z0 - half, get(a0 - side * half, h, z0 - half));
                if (h < 3 || z == z0) {
                    put(a0 - side * half, h, z, air);
                    put(a0 - side * (half + 1), h, z, air);
                }
            }
        }
        put(a0, 6, z0, "lantern[hanging=false]");
        put(a0, 5, z0, "polished_diorite");
        for (int h = 1; h <= 4; ++h) {
            put(a0, h, z0, "quartz_pillar[axis=y]");
        }
    }

    void crossing_spire() {
        constexpr int base = high_wall + 9;
        constexpr double radius = 7.3;
        const auto octagon = [](int i, int k) {
            return std::max({static_cast<double>(std::abs(i)), static_cast<double>(std::abs(k)), (std::abs(i) + std::abs(k)) * 0.72});
        };
        for (int i = -9; i <= 9; ++i) {
            for (int k = -9; k <= 9; ++k) {
                const double d = octagon(i, k);
                for (int h = high_wall; h <= base + 12; ++h) {
                    if (d > radius) {
                        continue;
                    }
                    if (d <= radius - 1.2) {
                        put(i, h, crossing_ + k, air);
                    } else {
                        const bool window = h > base + 3 && h < base + 10 && (std::abs(i) <= 1 || std::abs(k) <= 1) && std::min(std::abs(i), std::abs(k)) < 2;
                        put(i, h, crossing_ + k, window ? Mix(w_.id(glass(2, h))) : wall_);
                    }
                }
                if (d > radius && d <= radius + 1.2) {
                    put(i, base + 12, crossing_ + k, "quartz_slab[type=top]");
                    if ((i + k) % 2 == 0) {
                        put(i, base + 13, crossing_ + k, "diorite_wall");
                    }
                }
                for (int h = 0; h <= 33; ++h) {
                    const double r = (radius + 0.4) * std::pow(1 - h / 34.0, 1.12);
                    if (d <= r && d > r - 1.7) {
                        put(i, base + 13 + h, crossing_ + k, spire_);
                    }
                }
            }
        }
        for (int h = 0; h < 5; ++h) {
            put(0, base + 47 + h, crossing_, h == 1 ? "gold_block" : h == 4 ? "waxed_lightning_rod[facing=up]" : "diorite_wall");
        }
        // A gallery round the lantern joins the spaces above the four vaults.
        for (int i = -8; i <= 8; ++i) {
            for (int k = -8; k <= 8; ++k) {
                const double d = octagon(i, k);
                if (d <= radius && d > radius - 3.4) {
                    put(i, high_wall - 1, crossing_ + k, "polished_diorite");
                    if (d <= radius - 2.3) {
                        put(i, high_wall, crossing_ + k, "dark_oak_fence");
                    }
                }
            }
        }
        for (const Dir d : all_dirs) {
            for (int out = 6; out <= 9; ++out) {
                const int a = dx(d) * out, z = crossing_ + dz(d) * out;
                put(a, high_wall - 1, z, "polished_diorite");
                for (int h = high_wall; h <= high_wall + 1; ++h) {
                    if (get(a, h, z) != air) {
                        put(a, h, z, air);
                    }
                }
            }
        }
        // A great wheel of light hangs in the lantern.
        for (int h = 24; h < base + 46 && (h <= base + 12 || get(0, h, crossing_) == air); ++h) {
            put(0, h, crossing_, "iron_chain[axis=y]");
        }
        for (int i = -3; i <= 3; ++i) {
            for (int k = -3; k <= 3; ++k) {
                const double d = std::hypot(i, k);
                if (d > 2.2 && d < 3.65) {
                    put(i, 23, crossing_ + k, "gold_block");
                    if ((i + k) % 2 == 0) {
                        put(i, 22, crossing_ + k, "lantern[hanging=true]");
                    }
                } else if (i == 0 || k == 0) {
                    put(i, 23, crossing_ + k, "iron_bars");
                }
            }
        }
    }

    void flying_buttresses() {
        for (int z = apse_z_; z < south_ - 14; z += bay) {
            if (std::abs(z - crossing_) <= nave_half + 1) {
                continue;
            }
            for (const int side : {-1, 1}) {
                for (int h = 1; h <= 22; ++h) {
                    for (int out = aisle_half + 1; out <= aisle_half + (h < 10 ? 4 : 3); ++out) {
                        put(side * out, h, z, h < 3 ? base_ : pier_);
                    }
                }
                put(side * (aisle_half + 4), 10, z, stairs("quartz", side > 0 ? Dir::west : Dir::east));
                for (int h = 23; h <= 27; ++h) {
                    put(side * (aisle_half + 2), h, z, h < 25 ? pier_ : Mix(w_.id("diorite_wall")));
                }
                // The flying arch, meeting the nave wall below its cornice.
                for (int out = nave_half + 1; out <= aisle_half + 1; ++out) {
                    const double t = static_cast<double>(aisle_half + 2 - out) / (aisle_half + 1 - nave_half);
                    const int top = 21 + static_cast<int>(std::lround(t * 6));
                    const int under = 15 + static_cast<int>(std::lround(8.5 * std::sin(t * std::numbers::pi / 2)));
                    for (int h = under; h <= top; ++h) {
                        if (h >= top - 1 || h <= under + 1 || t > 0.9) {
                            put(side * out, h, z, h == top ? Mix(w_.id(stairs("quartz", side > 0 ? Dir::west : Dir::east))) : pier_);
                        }
                    }
                }
            }
        }
    }

    void furnish() {
        const BlockId carpet = w_.id("red_carpet");
        for (int z = apse_z_ - 2; z < south_ - 3; ++z) {
            for (int a = -1; a <= 1; ++a) {
                if (get(a, 1, z) == air) {
                    put(a, 1, z, carpet);
                }
            }
        }
        // Pews.
        for (int z = crossing_ + nave_half + 3; z < south_ - 16; z += 2) {
            for (int a = 3; a <= 6; ++a) {
                for (const int side : {-1, 1}) {
                    put(side * a, 1, z, stairs("dark_oak", Dir::south));
                }
            }
        }
        // The altar on its steps.
        for (int z = apse_z_ - 6; z <= apse_z_ + 1; ++z) {
            for (int a = -5; a <= 5; ++a) {
                if (std::hypot(a, std::max(0, apse_z_ - z)) > 6.4) {
                    continue;
                }
                put(a, 1, z, z == apse_z_ + 1 ? Mix(w_.id(stairs("quartz", Dir::north))) : Mix(w_.id("polished_diorite")));
            }
        }
        for (int a = -2; a <= 2; ++a) {
            put(a, 2, apse_z_ - 4, "chiseled_quartz_block");
            put(a, 3, apse_z_ - 4, a % 2 == 0 ? "white_carpet" : "candle[candles=3,lit=true]");
        }
        put(0, 3, apse_z_ - 4, "gold_block");
        put(0, 4, apse_z_ - 4, "lantern[hanging=false]");
        // The organ over the west door: pipes of different lengths.
        // The player comes from either tower.
        for (int a = -7; a <= 7; ++a) {
            put(a, 12, south_ - 4, "dark_oak_planks");
            put(a, 12, south_ - 3, "dark_oak_planks");
            put(a, 12, south_ - 5, "dark_oak_planks");
            put(a, 13, south_ - 5, a == 0 ? "note_block" : "dark_oak_fence");
        }
        put(0, 13, south_ - 4, stairs("dark_oak", Dir::south));
        for (int a = -5; a <= 5; a += 1) {
            const int tall = 14 + (std::abs(a) == 5 ? 4 : std::abs(a) == 4 ? 3 : 0);
            for (int h = 13; h <= tall; ++h) {
                put(a, h, south_ - 3, "iron_block");
            }
        }
        put(0, 17, south_ - 2, "lantern[hanging=false]");  // lights the rose from behind
        // Side chapels' candles, and tombs in the transept.
        for (int z = crossing_ + nave_half + 6; z < south_ - 16; z += bay) {
            for (const int side : {-1, 1}) {
                put(side * 12, 1, z, "polished_andesite");
                put(side * 12, 2, z, "candle[candles=4,lit=true]");
                put(side * 11, 11, z, "lantern[hanging=true]");
                put(side * 11, 12, z, "iron_chain[axis=y]");
            }
        }
        for (const int side : {-1, 1}) {
            for (int k = -4; k <= 4; k += 4) {
                for (int i = 0; i <= 2; ++i) {
                    put(side * (17 + i), 1, crossing_ + k, i == 2 ? "chiseled_stone_bricks" : "smooth_stone_slab[type=double]");
                }
                put(side * 17, 2, crossing_ + k, "potted_white_tulip");
            }
            put(side * 15, 1, crossing_ + 2, "lantern[hanging=false]");
        }
    }

    void crypt() {
        const Mix stone = w_.mix({{"deepslate_bricks", 3}, {"cobbled_deepslate", 2}, {"tuff_bricks", 2}, {"cracked_deepslate_bricks", 1}});
        const int z0 = north_ + 10, z1 = crossing_ + 10;
        for (int z = z0; z <= z1; ++z) {
            for (int a = -10; a <= 10; ++a) {
                const bool edge = std::abs(a) == 10 || z == z0 || z == z1;
                const int lift = (a + 100) % 5 == 0 || (z - z0) % 5 == 0 ? 0 : 1;
                for (int h = -8; h <= -1; ++h) {
                    const bool solid = edge || h == -8 || h >= -3 + lift;
                    put(a, h, z, solid ? stone : Mix(air));
                }
                if (!edge && (a + 100) % 5 == 0 && (z - z0) % 5 == 0 && a != 0) {
                    for (int h = -7; h <= -3; ++h) {
                        put(a, h, z, "polished_basalt[axis=y]");
                    }
                } else if (!edge && (a + 100) % 5 == 2 && (z - z0) % 5 == 2) {
                    put(a, -3, z, "soul_lantern[hanging=true]");
                    if (std::abs(a) > 5) {
                        put(a, -7, z, "chiseled_deepslate");
                        put(a, -7, z + 1, "polished_deepslate_slab[type=double]");
                        put(a, -6, z, "candle[candles=2,lit=true]");
                    }
                }
            }
        }
        // Down from the north aisle.
        flight(w_, cx_ + 10, y_ - 8, crossing_ + 1, Dir::south, 8, 2, "deepslate_brick", stone);
    }

    World& w_;
    int cx_, north_, south_, y_;
    int apse_z_ = 0, crossing_ = 0;
    Mix wall_, base_, pier_, roof_, spire_;
};

}  // namespace

void build_cathedral(World& world, const CityPlan& plan) { Cathedral(world, plan).build(); }
