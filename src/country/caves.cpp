#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "country/nature.hpp"

namespace nature {

namespace {

constexpr double kOpenWay = 13;  // the way in may be nearer to the surface than the rest
constexpr int kDeepest = bottom_y + 5;

enum class Theme : std::uint8_t { plain, dripstone, crystal, grotto, lake, mine };

struct Room {
    double x, z;   // within the region
    int floor;     // the highest solid block one walks on
    double radius;
    double high;
    Theme theme;
    double from;   // the direction in which one enters
};

struct Hollow {
    Theme theme;
    bool path;  // kept free, so that one can always walk through
};

class Digger {
public:
    Digger(Wild& wild, const Strata& strata, std::vector<Cavern>& caverns)
        : g_(wild), w_(wild.world), strata_(strata), noise_(stream_seed(wild.atlas.seed(), "caves")), caverns_(caverns) {
        for (const std::string& state : w_.palette().states()) {
            const std::string_view name = std::string_view(state).substr(0, state.find('['));
            loose_.push_back(name == "minecraft:sand" || name == "minecraft:red_sand" || name == "minecraft:gravel" ? 1 : 0);
        }
    }

    void dig() {
        // How high the rock is beside each column, since a cave may break out through a cliff as well as upwards.
        const auto lowest = [&](int x, int z, int reach) {
            int low = top_y;
            for (int oz = -reach; oz <= reach; ++oz) {
                for (int ox = -reach; ox <= reach; ++ox) {
                    if (ox * ox + oz * oz <= reach * reach) {
                        low = std::min(low, g_.inside(x + ox, z + oz) ? g_.top(x + ox, z + oz) : bottom_y);
                    }
                }
            }
            return low;
        };
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                constexpr int kWall = 4;
                highest_(x, z) = static_cast<short>(std::min(lowest(x, z, 1) - kCaveCover - 1, lowest(x, z, kWall) - 2));
            }
        }
        veins();
        Rng rng(hash_at(noise_, w_.x0(), 0, w_.z0()));
        const int wanted = rng.pick(2, 3);
        for (int i = 0; i < wanted; ++i) {
            cave(Rng(rng.bits()));
        }
        mine(Rng(rng.bits()));
    }

private:
    static std::uint32_t key(int x, int y, int z) { return static_cast<std::uint32_t>((x * region_size + z) * 256 + (y - bottom_y)); }
    static Vec3 spot_of(std::uint32_t k) {
        return {static_cast<int>(k / 256 / region_size), static_cast<int>(k % 256) + bottom_y, static_cast<int>(k / 256 % region_size)};
    }
    BlockId get(int x, int y, int z) const { return w_.get(g_.wx(x), y, g_.wz(z)); }
    void set(int x, int y, int z, BlockId id) { w_.set(g_.wx(x), y, g_.wz(z), id); }

    // Ore in the rock, wherever a cave, a mine or a player may lay it open.
    void veins() {
        struct Ore {
            std::string_view name;
            int low, high, size, count;
        };
        static constexpr std::array kOres{Ore{"coal_ore", 40, 170, 16, 260}, Ore{"iron_ore", 38, 130, 9, 170}, Ore{"copper_ore", 45, 110, 11, 120}, Ore{"gold_ore", 36, 62, 8, 50},
                                          Ore{"redstone_ore", 34, 50, 7, 40}, Ore{"lapis_ore", 34, 56, 6, 26}, Ore{"diamond_ore", 33, 44, 5, 16}, Ore{"emerald_ore", 90, 190, 3, 40},
                                          Ore{"granite", 40, 150, 90, 60}, Ore{"tuff", 34, 120, 90, 50}, Ore{"diorite", 40, 150, 80, 40}};
        const BlockId stone = w_.id("stone");
        Rng rng(hash_at(noise_ ^ 1, w_.x0(), 0, w_.z0()));
        for (const Ore& ore : kOres) {
            const BlockId id = w_.id(ore.name);
            for (int i = 0; i < ore.count; ++i) {
                double x = rng.range(3, region_size - 3), y = rng.range(ore.low, ore.high), z = rng.range(3, region_size - 3);
                const double step_x = rng.range(-1, 1), step_y = rng.range(-0.4, 0.4), step_z = rng.range(-1, 1);
                const double thick = ore.size > 50 ? 2.6 : 1.0;
                for (int k = 0; k < ore.size / 4 + 2; ++k) {
                    for (int oz = -2; oz <= 2; ++oz) {
                        for (int oy = -2; oy <= 2; ++oy) {
                            for (int ox = -2; ox <= 2; ++ox) {
                                if (ox * ox + oy * oy + oz * oz <= thick * thick * rng.range(0.4, 1.3)) {
                                    const int gx = g_.wx(static_cast<int>(x) + ox), gy = static_cast<int>(y) + oy, gz = g_.wz(static_cast<int>(z) + oz);
                                    if (w_.get(gx, gy, gz) == stone) {
                                        w_.set(gx, gy, gz, id);
                                    }
                                }
                            }
                        }
                    }
                    x += step_x;
                    y += step_y;
                    z += step_z;
                }
            }
        }
    }

    // May this column be hollow from the floor up to this height? Enough rock must stay above, and nothing else be near.
    bool sound(int x, int z, int roof) const {
        constexpr int kMargin = 9;
        return g_.inside(x, z, kMargin) && !g_.used(x, z) && g_.road_distance(x, z) > 4 && g_.waters.out(x, z) > 4 && roof <= highest_(x, z);
    }
    bool sound_disc(double x, double z, double radius, int roof) const {
        const int reach = static_cast<int>(radius) + 2;
        for (int oz = -reach; oz <= reach; oz += 2) {
            for (int ox = -reach; ox <= reach; ox += 2) {
                if (std::hypot(ox, oz) <= reach && !sound(static_cast<int>(x) + ox, static_cast<int>(z) + oz, roof)) {
                    return false;
                }
            }
        }
        return true;
    }

    struct Mouth {
        double x, z, angle;
        int floor;
    };
    // A place where the ground rises steeply enough to walk straight into the hill.
    std::optional<Mouth> find_mouth(Rng& rng, bool straight, int tries) const {
        for (int attempt = 0; attempt < tries; ++attempt) {
            const int x = rng.pick(30, region_size - 31), z = rng.pick(30, region_size - 31);
            const double angle = straight ? rng.pick(0, 3) * std::numbers::pi / 2 : rng.range(0, 2 * std::numbers::pi);
            const double ax = std::cos(angle), az = std::sin(angle);
            const auto along = [&](double t) { return g_.top(static_cast<int>(std::lround(x + ax * t)), static_cast<int>(std::lround(z + az * t))); };
            const int y = g_.top(x, z);
            // Nearly level in front, and high soon behind.
            if (y <= sea_level + 3 || y > 185 || along(5) < y + 4 || along(10) < y + 9 || along(18) < y + 11 || along(-4) > y + 1 || along(-4) < y - 3) {
                continue;
            }
            if (g_.is_free(x, z, 5, 6, 5)) {
                return Mouth{x + 0.0, z + 0.0, angle, y};
            }
        }
        return std::nullopt;
    }

    void hollow(int x, int y, int z, Theme theme, bool path, bool at_mouth) {
        if (!g_.inside(x, z, 4) || y <= bottom_y + 1 || y >= top_y || (!at_mouth && y > highest_(x, z))) {
            return;
        }
        const auto [entry, is_new] = hollow_.try_emplace(key(x, y, z), Hollow{theme, path});
        if (!is_new) {
            entry->second.path |= path;
        } else {
            order_.push_back(entry->first);
        }
    }

    // A passage with a level or gently sloping floor.
    void tunnel(double x0, double z0, int floor0, double level0, double x1, double z1, int floor1, double level1, bool mouth) {
        const double length = std::hypot(x1 - x0, z1 - z0);
        const double nx = -(z1 - z0) / length, nz = (x1 - x0) / length;
        for (double at = mouth ? -3 : 0; at <= length; at += 0.5) {
            const double t = clamp01(at / length);
            const double sway = 3.4 * std::sin(t * std::numbers::pi) * std::sin(t * 9 + x0);
            const double x = x0 + (x1 - x0) * at / length + nx * sway, z = z0 + (z1 - z0) * at / length + nz * sway;
            const double part = clamp01((at - level0) / std::max(1.0, length - level0 - level1));
            const int floor = static_cast<int>(std::lround(lerp(floor0, floor1, part)));
            const double radius = 2.1 + 1.3 * noise2(noise_ ^ 2, x / 7, z / 7) + (mouth ? 1.2 * smoothstep(7, 0, at) : 0);
            const bool at_mouth = mouth && at < kOpenWay;
            const int reach = static_cast<int>(radius) + 1;
            for (int oz = -reach; oz <= reach; ++oz) {
                for (int ox = -reach; ox <= reach; ++ox) {
                    const int cx = static_cast<int>(std::floor(x)) + ox, cz = static_cast<int>(std::floor(z)) + oz;
                    const double off = std::hypot(cx + 0.5 - x, cz + 0.5 - z);
                    if (off > radius) {
                        continue;
                    }
                    const double arch = 1.7 + 2.4 * std::sqrt(1 - off * off / (radius * radius)) + 1.2 * (noise2(noise_ ^ 3, cx / 3.0, cz / 3.0) - 0.4);
                    const int roof = floor + std::max(off < 1.3 ? 3 : 2, static_cast<int>(std::lround(arch)));
                    for (int y = floor + 1; y <= roof; ++y) {
                        hollow(cx, y, cz, Theme::plain, off < 1.4 && y < floor + 4, at_mouth);
                    }
                }
            }
        }
    }

    void room(const Room& r) {
        const int reach = static_cast<int>(r.radius * 1.2) + 1;
        for (int oz = -reach; oz <= reach; ++oz) {
            for (int ox = -reach; ox <= reach; ++ox) {
                const int x = static_cast<int>(r.x) + ox, z = static_cast<int>(r.z) + oz;
                const double off = std::hypot(ox, oz) / (r.radius * (0.82 + 0.36 * noise2(noise_ ^ 4, x / 5.0, z / 5.0)));
                if (off >= 1) {
                    continue;
                }
                const double bumps = noise2(noise_ ^ 5, x / 3.5, z / 3.5);
                const int floor = r.floor + (off > 0.45 && bumps > 0.68 ? 1 : 0);
                const int roof = r.floor + static_cast<int>(1.5 + r.high * std::sqrt(1 - off * off) + 1.6 * (bumps - 0.5));
                for (int y = floor + 1; y <= roof; ++y) {
                    hollow(x, y, z, r.theme, false, false);
                }
            }
        }
    }

    bool meets_other(double x, double z, int floor, const std::vector<Vec3>& walked, double keep_x, double keep_z) const {
        return std::ranges::any_of(walked, [&](const Vec3& p) {
            return std::hypot(p.x - x, p.z - z) < 8 && std::abs(p.y - floor) < 11 && std::hypot(p.x - keep_x, p.z - keep_z) > 11;
        });
    }

    void cave(Rng rng) {
        for (int attempt = 0; attempt < 60; ++attempt) {
            const auto mouth = find_mouth(rng, false, 400);
            if (!mouth) {
                return;
            }
            Room first{};
            first.radius = rng.range(4.5, 6.5);
            const double length = rng.range(19, 27);
            first.x = mouth->x + std::cos(mouth->angle) * length;
            first.z = mouth->z + std::sin(mouth->angle) * length;
            first.floor = mouth->floor - rng.pick(5, 9);
            first.high = rng.range(4.5, 6.5);
            first.theme = Theme::plain;
            first.from = mouth->angle;
            if (!sound_disc(first.x, first.z, first.radius, first.floor + static_cast<int>(first.high) + 3)) {
                continue;
            }
            bool covered = true;
            for (double at = kOpenWay; at < length && covered; at += 1) {
                const int floor = static_cast<int>(lerp(mouth->floor, first.floor, at / length)) + 1;
                covered = sound_disc(lerp(mouth->x, first.x, at / length), lerp(mouth->z, first.z, at / length), 4, floor + 4);
            }
            if (!covered) {
                continue;
            }
            std::vector<Room> rooms{first};
            struct Link {
                std::size_t from, to;
            };
            std::vector<Link> links;
            std::vector<Vec3> walked;
            const auto walk = [&](double x0, double z0, int f0, double x1, double z1, int f1) {
                const int steps = static_cast<int>(std::hypot(x1 - x0, z1 - z0) / 2) + 1;
                for (int i = 0; i <= steps; ++i) {
                    const double t = static_cast<double>(i) / steps;
                    walked.push_back({static_cast<int>(lerp(x0, x1, t)), static_cast<int>(lerp(f0, f1, t)), static_cast<int>(lerp(z0, z1, t))});
                }
            };
            walk(mouth->x, mouth->z, mouth->floor, first.x, first.z, first.floor);
            const std::size_t most = static_cast<std::size_t>(rng.pick(7, 12));
            for (int tries = 0; tries < 160 && rooms.size() < most; ++tries) {
                // Mostly onwards from the newest room, now and then a branch from an older one.
                const std::size_t from = rng.chance(0.65) ? rooms.size() - 1 : static_cast<std::size_t>(rng.pick(0, static_cast<int>(rooms.size()) - 1));
                const Room& old = rooms[from];
                Room next{};
                next.from = old.from + rng.range(-1.7, 1.7);
                next.radius = rng.chance(0.25) ? rng.range(8, 12) : rng.range(4.5, 7.5);
                next.high = next.radius > 8 ? rng.range(8, 12) : rng.range(4.5, 7);
                const double away = old.radius + next.radius + rng.range(8, 20);
                next.x = old.x + std::cos(next.from) * away;
                next.z = old.z + std::sin(next.from) * away;
                const double slope_room = away - (old.radius + next.radius) * 0.7;
                next.floor = old.floor + static_cast<int>(rng.range(-0.55, 0.12) * slope_room);
                if (next.floor < kDeepest + 3 || !sound_disc(next.x, next.z, next.radius * 1.2, next.floor + static_cast<int>(next.high) + 3)) {
                    continue;
                }
                bool good = true;
                for (double t = 0.1; t < 1 && good; t += 0.12) {
                    const double x = lerp(old.x, next.x, t), z = lerp(old.z, next.z, t);
                    const int floor = static_cast<int>(lerp(old.floor, next.floor, t));
                    good = sound_disc(x, z, 6, std::max(old.floor, next.floor) + 6) && !meets_other(x, z, floor, walked, old.x, old.z);
                }
                for (std::size_t i = 0; i < rooms.size() && good; ++i) {
                    const Room& other = rooms[i];
                    good = std::hypot(other.x - next.x, other.z - next.z) > (other.radius + next.radius) * 1.2 + 4 || std::abs(other.floor - next.floor) > 24;
                }
                if (!good) {
                    continue;
                }
                walk(old.x, old.z, old.floor, next.x, next.z, next.floor);
                links.push_back({from, rooms.size()});
                next.theme = next.radius > 8 ? (rng.chance(0.55) ? Theme::lake : Theme::dripstone) : rng.chance(0.5) ? Theme::dripstone : rng.chance(0.5) ? Theme::grotto : Theme::plain;
                rooms.push_back(next);
            }
            if (rooms.size() < 4) {
                continue;
            }
            // Something worth the walk at the far end.
            rooms.back().theme = Theme::crystal;
            rooms[rooms.size() / 2].theme = rng.chance(0.5) ? Theme::grotto : Theme::lake;

            begin();
            for (const Room& r : rooms) {
                room(r);
            }
            tunnel(mouth->x, mouth->z, mouth->floor, 4, first.x, first.z, first.floor, first.radius * 0.7, true);
            for (const Link& link : links) {
                const Room &a = rooms[link.from], &b = rooms[link.to];
                tunnel(a.x, a.z, a.floor, a.radius * 0.7, b.x, b.z, b.floor, b.radius * 0.7, false);
            }
            finish();
            for (const Room& r : rooms) {
                if (r.theme == Theme::lake) {
                    lake(r);
                }
            }
            adorn();
            Cavern cavern{{g_.wx(static_cast<int>(mouth->x)), mouth->floor + 1, g_.wz(static_cast<int>(mouth->z))}, {}, false};
            for (const Room& r : rooms) {
                cavern.rooms.push_back({g_.wx(static_cast<int>(r.x)), r.floor + 1, g_.wz(static_cast<int>(r.z))});
            }
            caverns_.push_back(std::move(cavern));
            dress_mouth(*mouth);
            return;
        }
    }

    void begin() {
        hollow_.clear();
        order_.clear();
    }

    // Takes the rock out, then paints what it leaves bare.
    void finish() {
        for (const std::uint32_t k : order_) {
            const Vec3 at = spot_of(k);
            set(at.x, at.y, at.z, air);
        }
        const Mix plain = w_.mix({{"stone", 5}, {"andesite", 2}, {"tuff", 2}, {"cobblestone", 1}});
        const Mix deep = w_.mix({{"deepslate[axis=y]", 5}, {"tuff", 3}, {"cobbled_deepslate", 1}});
        const Mix drip = w_.mix({{"dripstone_block", 5}, {"stone", 2}, {"granite", 2}, {"calcite", 0.7}});
        const Mix crystal = w_.mix({{"calcite", 3}, {"smooth_basalt", 3}, {"amethyst_block", 4}});
        const Mix green = w_.mix({{"moss_block", 5}, {"stone", 2}, {"mossy_cobblestone", 2}, {"clay", 1}});
        const Mix pale = w_.mix({{"calcite", 2}, {"stone", 3}, {"tuff", 3}, {"diorite", 1}});
        const Mix trail = w_.mix({{"gravel", 3}, {"stone", 3}, {"cobblestone", 2}, {"coarse_dirt", 2}});
        static constexpr std::array<Vec3, 6> kSides{Vec3{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}};
        for (const std::uint32_t k : order_) {
            const Vec3 at = spot_of(k);
            const Hollow& here = hollow_.at(k);
            for (const Vec3& side : kSides) {
                const int x = at.x + side.x, y = at.y + side.y, z = at.z + side.z;
                const BlockId old = get(x, y, z);
                if (old == air || !g_.inside(x, z) || g_.used(x, z)) {
                    continue;
                }
                const int gx = g_.wx(x), gz = g_.wz(z);
                const bool ore = w_.state(old).ends_with("_ore");
                if (y >= g_.top(x, z) - 1) {
                    // The skin of the hill keeps its look, but nothing loose may hang over the way in.
                    if (side.y == 1 && old < loose_.size() && loose_[old]) {
                        set(x, y, z, w_.id("sandstone"));
                    }
                    continue;
                }
                if (ore) {
                    continue;
                }
                const Mix* mix = y < 48 ? &deep : &plain;
                switch (here.theme) {
                    case Theme::dripstone: mix = &drip; break;
                    case Theme::crystal: mix = &crystal; break;
                    case Theme::grotto: mix = &green; break;
                    case Theme::lake: mix = &pale; break;
                    default: break;
                }
                if (side.y == -1 && here.path && here.theme != Theme::crystal && here.theme != Theme::grotto) {
                    mix = &trail;
                }
                set(x, y, z, here.theme == Theme::plain && side.y != -1 && y >= 48 ? strata_.at(gx, y, gz) : mix->at(gx, y, gz));
            }
        }
    }

    // Still water, flush with the floor, on both sides of the way through.
    void lake(const Room& r) {
        const BlockId water = w_.id("water[level=0]");
        const Mix bed = w_.mix({{"clay", 2}, {"stone", 2}, {"tuff", 2}, {"gravel", 1}});
        const int reach = static_cast<int>(r.radius * 1.2);
        std::vector<std::pair<int, int>> wet;
        Map<unsigned char>& marks = marks_;
        for (int oz = -reach; oz <= reach; ++oz) {
            for (int ox = -reach; ox <= reach; ++ox) {
                const int x = static_cast<int>(r.x) + ox, z = static_cast<int>(r.z) + oz;
                if (std::hypot(ox, oz) > r.radius * 0.92 || get(x, r.floor + 1, z) != air || get(x, r.floor + 2, z) != air || get(x, r.floor, z) == air) {
                    continue;
                }
                bool path = false;
                for (int k = 1; k <= 3; ++k) {
                    const auto found = hollow_.find(key(x, r.floor + k, z));
                    path |= found != hollow_.end() && found->second.path;
                }
                if (!path) {
                    wet.emplace_back(x, z);
                    marks(x, z) = 1;
                }
            }
        }
        // Only where the rock round it is whole, down to the bed.
        constexpr int kDeep = 3;
        bool changed = true;
        while (changed) {
            changed = false;
            for (const auto& [x, z] : wet) {
                if (!marks(x, z)) {
                    continue;
                }
                bool holds = true;
                for (int y = r.floor - kDeep; y <= r.floor && holds; ++y) {
                    holds = get(x, y, z) != air;
                    for (const Dir d : all_dirs) {
                        holds = holds && (marks(x + dx(d), z + dz(d)) || get(x + dx(d), y, z + dz(d)) != air);
                    }
                }
                if (!holds) {
                    marks(x, z) = 0;
                    changed = true;
                }
            }
        }
        for (const auto& [x, z] : wet) {
            if (!marks(x, z)) {
                continue;
            }
            const double off = std::hypot(x - r.x, z - r.z) / r.radius;
            const int deep = off < 0.55 ? kDeep - 1 : off < 0.8 ? 2 : 1;
            set(x, r.floor - deep, z, unit_at(noise_, x, 9, z) < 0.05 ? w_.id("sea_lantern") : bed.at(x, r.floor, z));
            for (int y = r.floor - deep + 1; y <= r.floor; ++y) {
                set(x, y, z, water);
            }
        }
        for (const auto& [x, z] : wet) {
            marks(x, z) = 0;
        }
    }

    void drip(int x, int y, int z, int length, bool down) {
        for (int i = 0; i < length; ++i) {
            const int from_tip = length - 1 - i;
            const std::string_view thick = i == 0 && length > 2 ? "base" : from_tip == 0 ? "tip" : from_tip == 1 ? "frustum" : "middle";
            set(x, down ? y - i : y + i, z, w_.id("pointed_dripstone[thickness=" + std::string(thick) + ",vertical_direction=" + (down ? "down" : "up") + "]"));
        }
    }

    void adorn() {
        const std::array clusters{w_.id("amethyst_cluster[facing=up]"), w_.id("amethyst_cluster[facing=down]")};
        const BlockId water = w_.id("water[level=0]"), carpet = w_.id("moss_carpet"), azalea = w_.id("flowering_azalea"), spore = w_.id("spore_blossom"), shroom = w_.id("shroomlight"),
                      vine_tip = w_.id("cave_vines[age=25,berries=true]"), vine = w_.id("cave_vines_plant[berries=false]"), vine_lit = w_.id("cave_vines_plant[berries=true]"),
                      fern = w_.id("fern"), roots = w_.id("hanging_roots"), drip_block = w_.id("dripstone_block"), froglight = w_.id("pearlescent_froglight[axis=y]");
        for (const std::uint32_t k : order_) {
            const Vec3 at = spot_of(k);
            const Hollow here = hollow_.at(k);
            if (get(at.x, at.y, at.z) != air) {
                continue;
            }
            const double roll = unit_at(noise_ ^ 6, g_.wx(at.x), at.y, g_.wz(at.z));
            const BlockId above = get(at.x, at.y + 1, at.z), below = get(at.x, at.y - 1, at.z);
            const bool roof = above != air && above != water && at.y + 1 < g_.top(at.x, at.z) - 1, floor = below != air && below != water;
            int free = 0;  // height under a roof
            if (roof) {
                while (free < 20 && get(at.x, at.y - free, at.z) == air) {
                    ++free;
                }
            }
            if (here.theme == Theme::dripstone || here.theme == Theme::lake || here.theme == Theme::plain) {
                const double much = here.theme == Theme::dripstone ? 0.26 : here.theme == Theme::lake ? 0.12 : 0.05;
                if (roof && roll < much && free >= 4 && !(here.path && free < 6)) {
                    const int ground = at.y - free;
                    if (!here.path && here.theme == Theme::dripstone && roll < 0.025 && free <= 9 && get(at.x, ground, at.z) != water) {
                        for (int y = at.y; y > ground; --y) {
                            set(at.x, y, at.z, drip_block);  // a pillar from floor to roof
                        }
                        continue;
                    }
                    const int length = std::min(free - 3, 1 + static_cast<int>(roll * 997) % 4);
                    if (length > 0) {
                        set(at.x, at.y + 1, at.z, drip_block);
                        drip(at.x, at.y, at.z, length, true);
                        // What drips from it has built one up below.
                        const auto low = hollow_.find(key(at.x, ground + 1, at.z));
                        if (free - length > 5 && low != hollow_.end() && !low->second.path && get(at.x, ground, at.z) != water && roll < much * 0.6) {
                            drip(at.x, ground + 1, at.z, std::min(3, length), false);
                        }
                    }
                    continue;
                }
            }
            if (here.theme == Theme::crystal) {
                if (roof && roll < 0.2) {
                    set(at.x, at.y, at.z, clusters[1]);
                } else if (floor && !here.path && roll < 0.24) {
                    set(at.x, at.y, at.z, clusters[0]);
                } else {
                    for (const Dir d : all_dirs) {
                        const BlockId wall = get(at.x - dx(d), at.y, at.z - dz(d));
                        if (wall != air && !here.path && wall < w_.palette().states().size() && w_.state(wall) == "minecraft:amethyst_block" && roll > 0.72) {
                            set(at.x, at.y, at.z, w_.id("amethyst_cluster[facing=" + std::string(name_of(d)) + "]"));
                            break;
                        }
                    }
                }
                if (roof && roll > 0.97) {
                    set(at.x, at.y + 1, at.z, froglight);
                }
                continue;
            }
            if (here.theme == Theme::grotto) {
                if (roof && roll < 0.2 && free >= 5) {
                    const int length = std::min(free - (here.path ? 4 : 2), 1 + static_cast<int>(roll * 1013) % 5);
                    set(at.x, at.y + 1, at.z, w_.id("moss_block"));
                    for (int i = 0; i < length; ++i) {
                        set(at.x, at.y - i, at.z, i == length - 1 ? vine_tip : unit_at(noise_, at.x, at.y - i, at.z) < 0.4 ? vine_lit : vine);
                    }
                } else if (roof && roll < 0.23) {
                    set(at.x, at.y + 1, at.z, w_.id("moss_block"));
                    set(at.x, at.y, at.z, spore);
                } else if (roof && roll < 0.29) {
                    set(at.x, at.y, at.z, roots);
                } else if (roof && roll > 0.965) {
                    set(at.x, at.y + 1, at.z, shroom);
                } else if (floor && w_.state(below) == "minecraft:moss_block") {
                    roll < 0.3 ? set(at.x, at.y, at.z, carpet) : roll < 0.36 ? set(at.x, at.y, at.z, fern) : roll > 0.97 && !here.path ? set(at.x, at.y, at.z, azalea) : void();
                }
                continue;
            }
            // Lichen that glows, so that one finds the way even without a torch.
            if (roll > 0.955) {
                for (const Dir d : all_dirs) {
                    const BlockId wall = get(at.x + dx(d), at.y, at.z + dz(d));
                    if (is_whole(wall)) {
                        set(at.x, at.y, at.z, w_.id("glow_lichen[" + std::string(name_of(d)) + "=true]"));
                        break;
                    }
                }
            }
        }
    }

    bool is_whole(BlockId id) const {
        if (id == air) {
            return false;
        }
        const std::string_view name = std::string_view(w_.state(id)).substr(10, w_.state(id).find('[') - 10);
        static constexpr std::array<std::string_view, 16> kWhole{"stone", "andesite", "tuff", "cobblestone", "deepslate", "cobbled_deepslate", "dripstone_block", "granite",
                                                                 "calcite", "diorite", "mossy_cobblestone", "moss_block", "dirt", "clay", "coarse_dirt", "smooth_basalt"};
        return std::ranges::contains(kWhole, name);
    }

    // Trees stay clear of the way in; roots and stones frame it.
    void dress_mouth(const Mouth& mouth) {
        for (int t = -6; t <= 9; ++t) {
            g_.take(static_cast<int>(mouth.x + std::cos(mouth.angle) * t), static_cast<int>(mouth.z + std::sin(mouth.angle) * t), t > 0 ? 4 : 2);
        }
        const Mix stone = w_.mix({{"mossy_cobblestone", 3}, {"andesite", 2}, {"stone", 3}});
        for (const int side : {-1, 1}) {
            for (int k = 0; k < 2; ++k) {
                const double t = -1.5 - k * 1.6, s = side * (4.2 + k * 0.7);
                const int x = static_cast<int>(mouth.x + std::cos(mouth.angle) * t - std::sin(mouth.angle) * s);
                const int z = static_cast<int>(mouth.z + std::sin(mouth.angle) * t + std::cos(mouth.angle) * s);
                if (!g_.inside(x, z)) {
                    continue;
                }
                const int y = g_.top(x, z);
                const int high = k == 0 ? 2 : 1;
                for (int i = 1; i <= high; ++i) {
                    if (get(x, y + i, z) == air && get(x, y + i - 1, z) != air) {
                        set(x, y + i, z, stone.at(g_.wx(x), y + i, g_.wz(z)));
                    }
                }
            }
        }
    }

    // ---- Old workings ----

    struct Gallery {
        int x, z;  // where it starts
        Dir along;
        int length, floor;
    };

    bool can_dig(const Gallery& g, int skip) const {
        for (int i = skip; i <= g.length + 1; ++i) {
            for (int s = -3; s <= 3; ++s) {
                if (!sound(g.x + dx(g.along) * i + dz(g.along) * s, g.z + dz(g.along) * i + dx(g.along) * s, g.floor + 5)) {
                    return false;
                }
            }
        }
        return true;
    }

    template <typename Visit>
    void along(const Gallery& g, Visit visit) const {
        for (int i = 0; i <= g.length; ++i) {
            for (int s = -2; s <= 2; ++s) {
                visit(i, s, g.x + dx(g.along) * i + dz(g.along) * s, g.z + dz(g.along) * i + dx(g.along) * s);
            }
        }
    }

    void hew(const Gallery& g, bool from_outside) {
        constexpr int kProps = 5;
        along(g, [&](int i, int s, int x, int z) {
            const bool wide = i % kProps == 2 || noise2(noise_ ^ 11, x / 3.0, z / 3.0) > 0.55;
            if (std::abs(s) == 2 && !wide) {
                return;
            }
            const int high = std::abs(s) == 2 ? 3 : 4;
            for (int y = g.floor + 1; y <= g.floor + high; ++y) {
                hollow(x, y, z, Theme::mine, std::abs(s) < 2, from_outside && i < 12);
            }
        });
    }

    void fit_out(const Gallery& g, Rng& rng, bool from_outside, bool collapsed) {
        constexpr int kProps = 5;
        const BlockId post = w_.id("spruce_log[axis=y]"), beam = w_.id(dx(g.along) != 0 ? "spruce_log[axis=z]" : "spruce_log[axis=x]"),
                      rail = w_.id(dx(g.along) != 0 ? "rail[shape=east_west]" : "rail[shape=north_south]"), lantern = w_.id("lantern[hanging=true]"), web = w_.id("cobweb"),
                      brace = w_.id("spruce_fence");
        const Mix floor = w_.mix({{"coarse_dirt", 3}, {"gravel", 3}, {"cobblestone", 2}, {"stone", 2}});
        const Mix sleepers = w_.mix({{"spruce_planks", 3}, {"coarse_dirt", 1}, {"gravel", 1}});
        const Mix rubble = w_.mix({{"cobblestone", 4}, {"andesite", 2}, {"stone", 3}, {"mossy_cobblestone", 1}});
        static constexpr std::array kOres{"coal_ore", "iron_ore", "copper_ore", "coal_ore", "gold_ore"};
        const BlockId ore = w_.id(rng.of(kOres));
        along(g, [&](int i, int s, int x, int z) {
            const int gx = g_.wx(x), gz = g_.wz(z);
            if (get(x, g.floor + 1, z) != air) {
                return;
            }
            if (get(x, g.floor, z) != air) {
                set(x, g.floor, z, s == 0 ? sleepers.at(gx, g.floor, gz) : floor.at(gx, g.floor, gz));
            }
            const bool roofed = !from_outside || i > 1;
            if (i % kProps == 2 && roofed) {
                if (std::abs(s) == 2) {
                    for (int y = g.floor + 1; y <= g.floor + 4; ++y) {
                        set(x, y, z, post);
                    }
                } else {
                    set(x, g.floor + 4, z, beam);
                    if (s == 0 && i % (2 * kProps) == 2) {
                        set(x, g.floor + 3, z, lantern);
                    } else if (std::abs(s) == 1) {
                        set(x, g.floor + 3, z, brace);
                    }
                }
            } else if (collapsed && i > g.length - 4) {
                for (int y = g.floor + 1; y <= g.floor + (i - g.length + 4) && y <= g.floor + 4; ++y) {
                    set(x, y, z, rubble.at(gx, y, gz));
                }
                return;
            } else if (std::abs(s) == 1 && get(x, g.floor + 4, z) == air && get(x, g.floor + 5, z) != air && rng.chance(0.04)) {
                set(x, g.floor + 4, z, web);
            }
            if (s == 0 && !(i > g.length * 0.6 && unit_at(noise_, gx, 3, gz) < 0.25)) {
                set(x, g.floor + 1, z, rail);
            }
            // The seam they followed shows in the walls.
            if (std::abs(s) >= 1 && roofed && i > 4) {
                for (int y = g.floor + 1; y <= g.floor + 3; ++y) {
                    const int wx = x + (s > 0 ? 1 : -1) * dz(g.along), wz = z + (s > 0 ? 1 : -1) * dx(g.along);
                    if (const BlockId wall = get(wx, y, wz); is_whole(wall) && noise3(noise_ ^ 12, gx / 4.0, y / 2.5, gz / 4.0) > 0.66) {
                        set(wx, y, wz, ore);
                    }
                }
            }
        });
    }

    void mine(Rng rng) {
        for (int attempt = 0; attempt < 50; ++attempt) {
            const auto mouth = find_mouth(rng, true, 160);
            if (!mouth) {
                continue;
            }
            const Dir in = std::cos(mouth->angle) > 0.5 ? Dir::east : std::cos(mouth->angle) < -0.5 ? Dir::west : std::sin(mouth->angle) > 0 ? Dir::south : Dir::north;
            Gallery main{static_cast<int>(mouth->x), static_cast<int>(mouth->z), in, rng.pick(38, 66), mouth->floor};
            constexpr int kSkip = 14;  // near the mouth the hill is still low
            while (main.length > 24 && !can_dig(main, kSkip)) {
                main.length -= 6;
            }
            if (main.length <= 24) {
                continue;
            }
            std::vector<Gallery> side;
            for (int at = 17; at < main.length - 4; at += rng.pick(9, 13)) {
                Gallery branch{main.x + dx(in) * at, main.z + dz(in) * at, turn(in, rng.chance(0.5) ? 1 : -1), rng.pick(12, 26), main.floor};
                while (branch.length > 7 && !can_dig(branch, 0)) {
                    branch.length -= 4;
                }
                if (branch.length > 7) {
                    side.push_back(branch);
                }
            }
            // A second level below, reached by a ladder.
            constexpr int kDown = 9;
            const int shaft_at = 21;
            const Dir right = turn(in, 1);
            std::optional<Gallery> lower;
            if (main.floor - kDown > kDeepest && main.length > shaft_at + 6) {
                Gallery below{main.x + dx(in) * (shaft_at - 3), main.z + dz(in) * (shaft_at - 3), in, main.length - 8, main.floor - kDown};
                while (below.length > 12 && !can_dig(below, 0)) {
                    below.length -= 5;
                }
                if (below.length > 12) {
                    lower = below;
                }
            }

            begin();
            hew(main, true);
            for (const Gallery& g : side) {
                hew(g, false);
            }
            const int sx = main.x + dx(in) * shaft_at + dx(right) * 2, sz = main.z + dz(in) * shaft_at + dz(right) * 2;
            if (lower) {
                hew(*lower, false);
                for (int y = lower->floor + 1; y <= main.floor + 3; ++y) {
                    hollow(sx, y, sz, Theme::mine, true, false);
                }
                for (int y = lower->floor + 1; y <= lower->floor + 3; ++y) {
                    hollow(sx - dx(right), y, sz - dz(right), Theme::mine, true, false);
                }
            }
            finish();
            fit_out(main, rng, true, false);
            for (const Gallery& g : side) {
                fit_out(g, rng, false, rng.chance(0.4));
                store(g, rng);
            }
            Cavern cavern{{g_.wx(main.x), main.floor + 1, g_.wz(main.z)}, {}, true};
            cavern.rooms.push_back({g_.wx(main.x + dx(in) * (main.length - 1)), main.floor + 1, g_.wz(main.z + dz(in) * (main.length - 1))});
            if (lower) {
                fit_out(*lower, rng, false, false);
                const BlockId ladder = w_.id("ladder[facing=" + std::string(name_of(opposite(right))) + "]");
                const Mix rock = w_.mix({{"stone", 3}, {"cobblestone", 1}, {"andesite", 1}});
                for (int y = lower->floor + 1; y <= main.floor + 1; ++y) {
                    if (get(sx + dx(right), y, sz + dz(right)) == air) {
                        set(sx + dx(right), y, sz + dz(right), rock.at(sx, y, sz));
                    }
                    set(sx, y, sz, ladder);
                }
                cavern.rooms.push_back({g_.wx(lower->x + dx(in) * (lower->length - 1)), lower->floor + 1, g_.wz(lower->z + dz(in) * (lower->length - 1))});
            }
            portal(main, rng);
            caverns_.push_back(std::move(cavern));
            return;
        }
    }

    void store(const Gallery& g, Rng& rng) {
        const int i = g.length - 1;
        const int x = g.x + dx(g.along) * i + dz(g.along), z = g.z + dz(g.along) * i + dx(g.along);
        if (get(x, g.floor + 1, z) == air && get(x, g.floor, z) != air && get(x, g.floor + 2, z) == air) {
            set(x, g.floor + 1, z, w_.id(rng.chance(0.5) ? "barrel[facing=up,open=false]" : "raw_iron_block"));
        }
    }

    // The timbered way in, with rails that run out to the heap of waste.
    void portal(const Gallery& g, Rng& rng) {
        const Dir right = turn(g.along, 1);
        const BlockId post = w_.id("spruce_log[axis=y]"), beam = w_.id(dx(g.along) != 0 ? "spruce_log[axis=z]" : "spruce_log[axis=x]"),
                      rail = w_.id(dx(g.along) != 0 ? "rail[shape=east_west]" : "rail[shape=north_south]"), lantern = w_.id("lantern[hanging=true]");
        const std::string roof = "spruce_stairs[half=bottom,shape=straight,facing=";
        const auto at = [&](int i, int s) { return std::pair{g.x + dx(g.along) * i + dx(right) * s, g.z + dz(g.along) * i + dz(right) * s}; };
        for (int i = -2; i <= 2; ++i) {
            for (int s = -3; s <= 3; ++s) {
                const auto [x, z] = at(i, s);
                if (!g_.inside(x, z)) {
                    continue;
                }
                for (int y = g.floor + 1; y <= g.floor + 7 && std::abs(s) < 2; ++y) {
                    if (i <= 0 || y <= g.floor + 3) {
                        set(x, y, z, air);
                    }
                }
                const bool frame = i == -2 || i == 0 || i == 2;
                if (std::abs(s) == 2 && frame) {
                    for (int y = g.floor + 4; y > g.floor - 4 && (y > g.floor || get(x, y, z) == air); --y) {
                        set(x, y, z, post);
                    }
                }
                if (frame && std::abs(s) <= 2) {
                    set(x, g.floor + 5, z, beam);
                }
                const Dir down = s > 0 ? opposite(right) : right;  // stairs climb towards the ridge
                if (s == 0) {
                    set(x, g.floor + 7, z, w_.id("spruce_slab[type=bottom]"));
                    set(x, g.floor + 6, z, w_.id("spruce_planks"));
                } else if (std::abs(s) <= 3) {
                    const int y = g.floor + 7 - std::abs(s);
                    set(x, y, z, w_.id(roof + std::string(name_of(down)) + "]"));
                    if (std::abs(s) == 1) {
                        set(x, g.floor + 5, z, i == -2 || i == 2 || i == 0 ? beam : air);
                    }
                }
            }
        }
        {
            const auto [x, z] = at(-2, 0);
            set(x, g.floor + 4, z, lantern);
        }
        // Rails and the heap, as far as the ground allows.
        int end = 0;
        for (int i = 0; i <= 9; ++i) {
            const auto [x, z] = at(-i, 0);
            if (!g_.inside(x, z, 6) || (i > 1 && (g_.used(x, z) || g_.waters.out(x, z) < 4 || g_.road_distance(x, z) < 3)) || std::abs(g_.top(x, z) - g.floor) > (i < 3 ? 3 : 0)) {
                break;
            }
            for (int y = g_.top(x, z) + 1; y <= g.floor; ++y) {
                set(x, y, z, w_.id("cobblestone"));
            }
            set(x, g.floor, z, w_.id(i % 2 == 0 ? "spruce_planks" : "gravel"));
            set(x, g.floor + 1, z, rail);
            end = i;
        }
        const auto [hx, hz] = at(-end - 1, rng.chance(0.5) ? 5 : -5);
        const Mix waste = w_.mix({{"gravel", 3}, {"cobblestone", 3}, {"andesite", 2}, {"tuff", 1}, {"coarse_dirt", 1}});
        if (g_.is_free(hx, hz, 4, 4, 5)) {
            for (int oz = -4; oz <= 4; ++oz) {
                for (int ox = -4; ox <= 4; ++ox) {
                    const int y = g_.top(hx + ox, hz + oz), high = static_cast<int>(3.6 - std::hypot(ox, oz) + noise2(noise_ ^ 13, (hx + ox) / 2.0, (hz + oz) / 2.0));
                    for (int k = 0; k <= high; ++k) {
                        set(hx + ox, y + k, hz + oz, waste.at(g_.wx(hx + ox), y + k, g_.wz(hz + oz)));
                    }
                }
            }
            g_.take(hx, hz, 4);
        }
        for (int i = -end - 1; i <= 8; ++i) {
            const auto [x, z] = at(i, 0);
            g_.take(x, z, i > 0 ? 4 : 3);
        }
    }

    Wild& g_;
    World& w_;
    const Strata& strata_;
    std::uint64_t noise_;
    std::vector<Cavern>& caverns_;
    std::vector<unsigned char> loose_;
    std::unordered_map<std::uint32_t, Hollow> hollow_;
    std::vector<std::uint32_t> order_;
    Map<short> highest_;  // up to where each column may be hollow
    Map<unsigned char> marks_;
};

}  // namespace

std::vector<Cavern> dig_caves(Wild& wild, const Strata& strata) {
    std::vector<Cavern> caverns;
    Digger(wild, strata, caverns).dig();
    return caverns;
}

}  // namespace nature
