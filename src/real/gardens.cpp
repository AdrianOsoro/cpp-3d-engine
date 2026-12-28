#include "real/gardens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace real::gardens {

namespace {

enum class Sort : std::uint8_t { none, park, clock, beds, roses, herbs, dry, ferns, kitchen };

struct Named {
    std::string_view name;
    Sort sort;
};
// The first that fits counts. Names are the map's.
constexpr std::array kNamed{
    Named{"Floral Clock", Sort::clock}, Named{"Star Bed", Sort::beds}, Named{"Rose Garden", Sort::roses}, Named{"Herb Garden", Sort::herbs}, Named{"Sensory Garden", Sort::herbs},
    Named{"Arid Garden", Sort::dry}, Named{"Fern Gully", Sort::ferns}, Named{"Kitchen Garden", Sort::kitchen}, Named{"Cook's Cottage Garden", Sort::kitchen},
    Named{"Grey Garden", Sort::beds}, Named{"Memorial Garden", Sort::beds}, Named{"Legacy Garden", Sort::beds}, Named{"Winter Garden", Sort::none},
    Named{"Royal Botanic Gardens", Sort::park}, Named{"Fitzroy Gardens", Sort::park}, Named{"Carlton Gardens", Sort::park}, Named{"Flagstaff Gardens", Sort::park},
    Named{"Treasury Gardens", Sort::park}, Named{"Queen Victoria Gardens", Sort::park}, Named{"Alexandra Gardens", Sort::park}, Named{"Parliament Gardens", Sort::park},
    Named{"St Vincent Gardens", Sort::park}, Named{"Darling Gardens", Sort::park}, Named{"Kings Domain", Sort::park}, Named{"Botanical Gardens", Sort::park},
};
Sort sort_of(const Area& a) {
    if (is_water(a.kind) || a.kind == AreaKind::pitch || a.kind == AreaKind::playground || a.kind == AreaKind::school || a.kind == AreaKind::residential || a.name.empty()) {
        return Sort::none;
    }
    for (const Named& n : kNamed) {
        if (a.name.contains(n.name)) {
            return n.sort;
        }
    }
    return Sort::none;
}

constexpr std::uint64_t kSeed = 0x6a4d;
constexpr std::array<std::string_view, 10> kFlowers{"red_tulip", "orange_tulip", "white_tulip", "pink_tulip", "poppy", "dandelion", "cornflower", "allium", "oxeye_daisy", "azure_bluet"};

class Gardener {
public:
    Gardener(World& world, const Ground& g) : world_(world), g_(g), s_(*g.survey), sorts_(s_.x0, s_.z0, kPad, Sort::none), lilies_(s_.x0, s_.z0, kPad, 0) {}

    void go() {
        bool any = false;
        for (const Area& a : s_.tile->areas) {  // the largest first, so small gardens lie on the parks round them
            if (const Sort sort = sort_of(a); sort != Sort::none) {
                fill_outline(a.outline, s_.x0, s_.z0, kPad, [&](int x, int z) { sorts_.at(x, z) = sort; });
                any = true;
            }
            if (is_water(a.kind) && (a.name.contains("Lily") || a.name.contains("Ornamental Lake") || a.name.contains("Central Lake"))) {
                const std::uint8_t many = a.name.contains("Lily") ? 2 : 1;
                fill_outline(a.outline, s_.x0, s_.z0, kPad, [&](int x, int z) { lilies_.at(x, z) = many; });
                any = true;
            }
        }
        if (!any) {
            return;
        }
        for (int z = world_.z0(); z < world_.z0() + region_size; ++z) {
            for (int x = world_.x0(); x < world_.x0() + region_size; ++x) {
                if (g_.cover.at(x, z) == Cover::water) {
                    lilies(x, z);
                } else if (g_.cover.at(x, z) == Cover::green && s_.built.at(x, z) == 0) {
                    plant(x, z);
                }
            }
        }
        for (const Area& a : s_.tile->areas) {
            if (a.name == "Floral Clock") {
                clock(a);
            }
        }
    }

private:
    std::string_view name_at(int x, int y, int z) const {
        std::string_view name = world_.state(world_.get(x, y, z));
        name.remove_prefix(name.find(':') + 1);
        return name.substr(0, name.find('['));
    }
    // Free grass, with nothing on it but wild grass; `y` is where a plant would stand.
    bool grass(int x, int z, int& y) const {
        y = g_.y_on(x, z);
        const std::string_view there = name_at(x, y, z);
        return name_at(x, y - 1, z) == "grass_block" && (world_.get(x, y, z) == air || there == "short_grass" || there == "fern");
    }
    void set(int x, int y, int z, std::string_view block) { world_.set(x, y, z, world_.id(block)); }
    void hedge(int x, int y, int z) { set(x, y, z, "azalea_leaves[distance=7,persistent=true,waterlogged=false]"); }

    void plant(int x, int z) {
        int y = 0;
        if (!grass(x, z, y)) {
            return;
        }
        const double chance = unit_at(kSeed, x, 0, z);
        switch (sorts_.at(x, z)) {
            case Sort::park: along_path(x, y, z); break;
            case Sort::beds:
                if (floor_mod(x + z / 3, 5) < 3) {
                    set(x, y, z, kFlowers[hash_at(kSeed, x / 6, 2, z / 6) % kFlowers.size()]);
                }
                break;
            case Sort::roses:
                if (floor_mod(x, 4) != 0 && floor_mod(z, 5) < 2) {
                    set(x, y, z, chance < 0.5 ? "poppy" : chance < 0.8 ? "pink_tulip" : "white_tulip");
                }
                break;
            case Sort::herbs:
                if (floor_mod(z, 4) != 0 && floor_mod(x, 4) != 0) {
                    set(x, y, z, hash_at(kSeed, floor_div(x, 4), 3, floor_div(z, 4)) % 3 == 0 ? "allium" : hash_at(kSeed, floor_div(x, 4), 3, floor_div(z, 4)) % 3 == 1 ? "fern" : "azure_bluet");
                }
                break;
            case Sort::kitchen:
                if (floor_mod(z, 3) == 0 && floor_mod(x, 7) != 0) {
                    set(x, y, z, floor_mod(z, 6) == 0 ? "cornflower" : "oxeye_daisy");
                }
                break;
            case Sort::dry:
                set(x, y, z, "air");
                set(x, y - 1, z, chance < 0.5 ? "coarse_dirt" : "sandstone");
                if (chance < 0.08) {
                    set(x, y, z, "dead_bush");
                }
                break;
            case Sort::ferns:
                if (chance < 0.45) {
                    set(x, y, z, "fern");
                } else if (chance < 0.52) {
                    set(x, y, z, "azalea");
                }
                break;
            default: break;
        }
    }

    // Stretches of flowers and of low hedge beside the path, with lawn between them.
    void along_path(int x, int y, int z) {
        const Near* path = s_.storeys.at(0).find(real::Sort::path, x, z);
        constexpr float kDeep = 2.6f, kHedge = 1.2f;
        constexpr int kStretch = 11, kGap = 3;
        if (path == nullptr || path->course < 0 || path->out <= 0 || path->out > kDeep) {
            return;
        }
        const Course& c = s_.courses[static_cast<std::size_t>(path->course)];
        if (path->s < kGap || path->s > c.length() - kGap) {
            return;  // corners stay open
        }
        const int at = static_cast<int>(path->s), stretch = at / kStretch;
        const std::uint64_t h = hash_at(kSeed, static_cast<int>(c.way->id % 100003), stretch, path->side > 0 ? 1 : 0);
        if (at % kStretch < kGap) {
            return;
        }
        if (h % 6 == 0) {
            const std::size_t colour = h / 8 % kFlowers.size();
            set(x, y, z, kFlowers[path->out > kHedge ? colour : (colour + 3) % kFlowers.size()]);
        } else if (h % 6 == 1 && path->out > kHedge) {
            hedge(x, y, z);
        }
    }

    void lilies(int x, int z) {
        if (lilies_.at(x, z) == 0) {
            return;
        }
        const double shore = s_.from_shore.at(x, z), patch = noise3(kSeed, x * 0.13, 0, z * 0.13);
        const bool grows = lilies_.at(x, z) == 2 ? patch > 0.4 && unit_at(kSeed, x, 1, z) < 0.6 : shore < 7 && patch > 0.58 && unit_at(kSeed, x, 1, z) < 0.5;
        const int y = g_.y_on(x, z);
        for (int up = -1; up <= 1 && grows; ++up) {
            if (name_at(x, y + up - 1, z) == "water" && world_.get(x, y + up, z) == air) {
                set(x, y + up, z, "lily_pad");
                return;
            }
        }
    }

    // A round bed with twelve marks and two hands, read from the side where the ground lies lower: the foot of the bed.
    void clock(const Area& a) {
        double cx = 0, cz = 0, radius = 0;
        for (const Metres p : a.outline.outer) {
            cx += p.x / static_cast<double>(a.outline.outer.size());
            cz += p.z / static_cast<double>(a.outline.outer.size());
        }
        for (const Metres p : a.outline.outer) {
            radius = std::max(radius, distance(p, {cx, cz}));
        }
        const int reach = static_cast<int>(radius) + 1;
        if (!g_.cover.has(column(cx) - reach, column(cz) - reach) || !g_.cover.has(column(cx) + reach, column(cz) + reach)) {
            return;
        }
        // Twelve o'clock points away from St Kilda Road, which passes to the west.
        constexpr double kTwelve = 0;
        for (int z = column(cz) - reach; z <= column(cz) + reach; ++z) {
            for (int x = column(cx) - reach; x <= column(cx) + reach; ++x) {
                const double off = distance({x + 0.5, z + 0.5}, {cx, cz});
                const Cover cover = g_.cover.at(x, z);
                if (off > radius || cover == Cover::path || cover == Cover::footpath || s_.built.at(x, z) != 0) {
                    continue;
                }
                const int y = g_.y_on(x, z);
                const double hour = (std::atan2(z + 0.5 - cz, x + 0.5 - cx) - kTwelve) * 6 / std::numbers::pi;
                const auto hand = [&](double points_to, double length) {
                    const double turn = points_to * std::numbers::pi / 6 + kTwelve, along = (x + 0.5 - cx) * std::cos(turn) + (z + 0.5 - cz) * std::sin(turn);
                    return along > -0.5 && along < length && std::abs((z + 0.5 - cz) * std::cos(turn) - (x + 0.5 - cx) * std::sin(turn)) < 0.6;
                };
                set(x, y, z, "air");
                set(x, y - 1, z, "grass_block[snowy=false]");
                if (off > radius - 1) {
                    set(x, y - 1, z, std::abs(hour - std::round(hour)) < 0.22 ? "smooth_quartz" : "stone_bricks");
                } else if (hand(2, radius - 1.5) || hand(10, radius * 0.55)) {  // ten past ten
                    set(x, y - 1, z, "white_concrete");
                } else {
                    set(x, y, z, off > radius * 0.66 ? "red_tulip" : off > radius * 0.33 ? "dandelion" : "cornflower");
                }
            }
        }
    }

    static int floor_div(int v, int by) { return column(static_cast<double>(v) / by); }
    static int floor_mod(int v, int by) { return v - floor_div(v, by) * by; }

    World& world_;
    const Ground& g_;
    const Survey& s_;
    Field<Sort> sorts_;
    Field<std::uint8_t> lilies_;
};

}  // namespace

void plant_gardens(World& world, const Ground& ground) { Gardener(world, ground).go(); }

}  // namespace real::gardens
