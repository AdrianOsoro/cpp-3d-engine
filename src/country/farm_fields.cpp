// Plants the fields. Everything here must look the same after a year in the live game, so there are no crops that can
// still grow: young corn is grass on ploughed soil, stubble is dry grass, and only ripe crops are crops. Farmland is
// watered by open channels or by small wells hidden under a carpet of the crop's own colour.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>

#include "country/farm_yard.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kWetReach = 4;        // farmland dries out further from water than this
constexpr int kChannelEvery = 9;
constexpr int kTramlines = 18;      // rows between a tractor's tracks through standing corn
constexpr int kWorkPlaces = 6;      // in one field, at most

enum class Border : std::uint8_t { hedge, wall, fence, ditch, balk, windbreak };

constexpr int wrap(int value, int by) { return (value % by + by) % by; }

class Planter {
public:
    Planter(World& world, const FarmLand& land, const FarmPlan& plan, Farms& farms) : w_(world), l_(land), p_(plan), farms_(farms) {
        grass_ = w_.id("grass_block[snowy=false]");
        moss_ = w_.id("moss_block");
        coarse_ = w_.id("coarse_dirt");
        soil_ = w_.id("farmland[moisture=7]");
        water_ = w_.id("water[level=0]");
        lane_ = w_.mix({{"coarse_dirt", 5}, {"packed_mud", 2}, {"dirt_path", 2}, {"grass_block[snowy=false]", 2}});
        dry_ground_ = w_.mix({{"coarse_dirt", 5}, {"packed_mud", 1}, {"rooted_dirt", 2}, {"smooth_sandstone", 0.6}});
        short_grass_ = w_.id("short_grass");
        fern_ = w_.id("fern");
        dry_grass_ = w_.id("short_dry_grass");
        packed_mud_ = w_.id("packed_mud");
        smooth_sandstone_ = w_.id("smooth_sandstone");
    }

    void run() {
        for (int f = 0; f < static_cast<int>(p_.fields.size()); ++f) {
            const FieldPlan& field = p_.fields[static_cast<std::size_t>(f)];
            if (field.size > 0) {
                plant(f, field);
            }
        }
        // Borders come last, so that nothing planted leans into a gate.
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                switch (p_.part(x, z)) {
                    case Part::edge: border(x, z); break;
                    case Part::gate_x:
                    case Part::gate_z: gate(x, z); break;
                    case Part::lane: surface(x, z, lane_.at(wx(x), top(x, z), wz(z))); break;
                    default: break;
                }
                if (p_.track(x, z) != 0) {
                    surface(x, z, lane_.at(wx(x), top(x, z), wz(z)));
                }
            }
        }
        for (const auto& [x, z] : hedge_trees_) {
            grow_tree(w_, wx(x), top(x, z) + 1, wz(z), Tree::oak, Rng(hash_at(l_.atlas.seed(), wx(x), 21, wz(z))));
        }
    }

private:
    int wx(int x) const { return l_.x0 + x; }
    int wz(int z) const { return l_.z0 + z; }
    int top(int x, int z) const { return static_cast<int>(l_.height(x, z)); }
    void surface(int x, int z, BlockId block) { w_.set(wx(x), top(x, z), wz(z), block); }
    void above(int x, int z, BlockId block, int up = 1) {
        if (block == dry_grass_) {
            const BlockId ground = w_.get(wx(x), top(x, z), wz(z));
            if (ground == packed_mud_ || ground == smooth_sandstone_) {
                return;  // nothing can root there, and the live game would break it
            }
        }
        w_.set(wx(x), top(x, z) + up, wz(z), block);
    }
    void above(int x, int z, std::string_view state, int up = 1) { above(x, z, w_.id(state), up); }
    bool in(int f, int x, int z) const { return Map<int>::inside(x, z) && p_.field(x, z) == f && p_.part(x, z) == Part::inside; }
    double roll(int x, int z, int salt) const { return unit_at(l_.atlas.seed() ^ 0xfa4, wx(x), salt, wz(z)); }

    // Which row a column is in, and how far along it.
    int row(const FieldPlan& field, int x, int z) const {
        const int u = field.turned ? wz(z) : wx(x), v = field.turned ? wx(x) : wz(z);
        return u + static_cast<int>(std::floor(field.slant * v));
    }
    int along(const FieldPlan& field, int x, int z) const { return field.turned ? wx(x) : wz(z); }
    static Dir across(const FieldPlan& field) { return field.turned ? Dir::south : Dir::east; }

    template <typename Action>
    void each(int f, const FieldPlan& field, Action action) {
        for (int z = field.box.z0; z <= field.box.z1; ++z) {
            for (int x = field.box.x0; x <= field.box.x1; ++x) {
                if (in(f, x, z)) {
                    action(x, z);
                }
            }
        }
    }

    // ---- Water ----

    // Whether water standing here would stay: its neighbours are at least as high.
    bool holds_water(int x, int z) const {
        return std::ranges::all_of(all_dirs, [&](Dir d) { return Map<int>::inside(x + dx(d), z + dz(d)) && top(x + dx(d), z + dz(d)) >= top(x, z); });
    }
    void wet(int f, int x, int z) {
        wet_(x, z) = 1;
        for (int b = -kWetReach; b <= kWetReach; ++b) {
            for (int a = -kWetReach; a <= kWetReach; ++a) {
                if (in(f, x + a, z + b) && top(x + a, z + b) == top(x, z) && wet_(x + a, z + b) == 0) {
                    wet_(x + a, z + b) = 2;
                }
            }
        }
    }

    // Afterwards wet_ is 1 for water, 2 for soil that is near enough to some, and 0 where neither is possible.
    void irrigate(int f, const FieldPlan& field, bool channels, std::string_view cover) {
        if (channels) {
            each(f, field, [&](int x, int z) {
                if (wrap(row(field, x, z), kChannelEvery) == 4 && holds_water(x, z)) {
                    wet(f, x, z);
                    surface(x, z, water_);
                    const int s = along(field, x, z);
                    if (wrap(s, 22) == 7) {
                        above(x, z, "spruce_slab[type=bottom]");  // a plank to cross by
                    } else if (wrap(s, 44) == 18) {
                        above(x, z, field.turned ? "spruce_fence_gate[facing=east,in_wall=false,open=false,powered=false]" : "spruce_fence_gate[facing=south,in_wall=false,open=false,powered=false]");
                    }
                }
            });
        }
        const BlockId lid = w_.id(cover);
        each(f, field, [&](int x, int z) {
            if (wet_(x, z) != 0) {
                return;
            }
            for (int b = kWetReach; b >= -kWetReach; --b) {
                for (int a = kWetReach; a >= -kWetReach; --a) {
                    if (in(f, x + a, z + b) && top(x + a, z + b) == top(x, z) && wet_(x + a, z + b) != 1 && holds_water(x + a, z + b)) {
                        wet(f, x + a, z + b);
                        surface(x + a, z + b, water_);
                        above(x + a, z + b, lid);
                        return;
                    }
                }
            }
        });
    }

    // ---- Crops ----

    void plant(int f, const FieldPlan& field) {
        using enum Crop;
        const bool dry = field.climate == Climate::dry;
        const bool channels = dry || (field.seed & 3) == 0;
        const auto bare = [&](int x, int z) { return dry ? dry_ground_.at(wx(x), 0, wz(z)) : coarse_; };
        const auto green = [&](int x, int z) { return dry && roll(x, z, 1) < 0.6 ? dry_ground_.at(wx(x), 0, wz(z)) : grass_; };
        walkable_.clear();
        const auto free = [&](int x, int z) { walkable_.push_back({x, z}); };

        // Crops on watered soil, in rows with bare ones between.
        const auto on_soil = [&](std::string_view crop, std::string_view cover, int period, int bare_from, bool tramlines) {
            irrigate(f, field, channels, cover);
            const BlockId plant_block = w_.id(crop);
            each(f, field, [&](int x, int z) {
                const int r = row(field, x, z);
                if (wet_(x, z) == 1) {
                    return;
                }
                const bool track = tramlines && (wrap(r, kTramlines) == 7 || wrap(r, kTramlines) == 10);
                if (wet_(x, z) == 0 || track || wrap(r, period) >= bare_from) {
                    surface(x, z, wet_(x, z) == 0 ? green(x, z) : bare(x, z));
                    free(x, z);
                    return;
                }
                surface(x, z, soil_);
                above(x, z, plant_block);
            });
        };

        switch (field.crop) {
            case wheat: on_soil("wheat[age=7]", "yellow_carpet", 1, 1, true); break;
            case green_corn: on_soil((field.seed & 16) != 0 ? "fern" : "short_grass", "moss_carpet", 1, 1, true); break;
            case potatoes: on_soil("potatoes[age=7]", "moss_carpet", 3, 2, false); break;
            case carrots: on_soil("carrots[age=7]", "moss_carpet", 3, 2, false); break;
            case beets: on_soil("beetroots[age=3]", "moss_carpet", 3, 2, false); break;
            case ploughed:
                irrigate(f, field, false, "brown_carpet");
                each(f, field, [&](int x, int z) {
                    if (wet_(x, z) != 1) {
                        const bool ridge = wrap(row(field, x, z), 3) != 0 && wet_(x, z) == 2;
                        surface(x, z, ridge ? soil_ : coarse_);
                        free(x, z);
                    }
                });
                break;
            case maize: plant_maize(f, field); break;
            case pumpkins:
            case melons: plant_gourds(f, field, field.crop == pumpkins ? "pumpkin" : "melon", channels); break;
            case sunflowers:
                each(f, field, [&](int x, int z) {
                    surface(x, z, coarse_);
                    if (wrap(row(field, x, z), 2) == 0 && roll(x, z, 2) < 0.95) {
                        above(x, z, "sunflower[half=lower]");
                        above(x, z, "sunflower[half=upper]", 2);
                    } else {
                        free(x, z);
                    }
                });
                break;
            case rape:
                each(f, field, [&](int x, int z) {
                    const int r = wrap(row(field, x, z), kTramlines);
                    surface(x, z, r == 7 || r == 10 ? coarse_ : grass_);
                    if (r == 7 || r == 10) {
                        free(x, z);
                    } else {
                        above(x, z, "dandelion");
                    }
                });
                break;
            case lavender: plant_flowers(f, field, {"allium"}, 3, 2, bare); break;
            case flax: plant_flowers(f, field, {"cornflower"}, 9, 8, bare); break;
            case tulips: plant_flowers(f, field, {"red_tulip", "orange_tulip", "pink_tulip", "white_tulip", "dandelion", "allium"}, 5, 4, bare); break;
            case stubble:
                each(f, field, [&](int x, int z) {
                    surface(x, z, bare(x, z));
                    if (wrap(row(field, x, z), 2) == 0 && roll(x, z, 2) < 0.85) {
                        above(x, z, dry_grass_);
                    }
                    free(x, z);
                });
                scatter_bales(f, field);
                break;
            case mown:
                each(f, field, [&](int x, int z) {
                    surface(x, z, wrap(row(field, x, z), 8) < 4 ? grass_ : moss_);
                    free(x, z);
                });
                scatter_bales(f, field);
                break;
            case pasture: lay_pasture(f, field, green); break;
            case rice:
            case cranberries: flood(f, field); break;
            case orchard:
            case olives:
            case dates: plant_grove(f, field, green); break;
            case vines: plant_vines(f, field, bare, green); break;
            case berries:
                each(f, field, [&](int x, int z) {
                    const bool bush = wrap(row(field, x, z), 3) == 0 && roll(x, z, 2) < 0.93;
                    surface(x, z, bush ? coarse_ : grass_);
                    if (bush) {
                        above(x, z, "sweet_berry_bush[age=3]");
                    } else {
                        free(x, z);
                    }
                });
                break;
            case hops: plant_hops(f, field, bare); break;
        }
        if (field.crop == wheat || field.crop == green_corn || field.crop == carrots || field.crop == pumpkins || field.crop == melons || field.crop == beets) {
            stand_scarecrow(f, field);
        }
        if (field.terrace > 1 && field.crop != rice) {
            cut_steps(f, field);
        }
        note_work(field);
    }

    // Stone steps from one terrace to the next, in line, every so often along the slope.
    void cut_steps(int f, const FieldPlan& field) {
        const std::string stone = field.climate == Climate::dry ? "sandstone" : "cobblestone";
        const auto stair = [&](int x, int z, int up, Dir to) {
            above(x, z, stone + "_stairs[facing=" + std::string(name_of(to)) + ",half=bottom]", up);
            for (int k = up + 1; k <= up + 3; ++k) {
                above(x, z, air, k);
            }
            std::erase(walkable_, std::pair{x, z});
        };
        each(f, field, [&](int x, int z) {
            for (const Dir d : all_dirs) {
                const int line = dx(d) != 0 ? wz(z) : wx(x), nx = x + dx(d), nz = z + dz(d), bx = x - dx(d), bz = z - dz(d);
                if (wrap(line, 24) != 11 || !in(f, nx, nz) || top(nx, nz) - top(x, z) != field.terrace || wet_(x, z) == 1) {
                    continue;
                }
                const auto trunk = [&](int a, int b) { return w_.state(w_.get(wx(a), top(a, b) + 1, wz(b))).contains("_log"); };
                if (trunk(x, z) || trunk(nx, nz) || trunk(bx, bz)) {
                    continue;
                }
                if (field.terrace == 3) {
                    if (!in(f, bx, bz) || top(bx, bz) != top(x, z)) {
                        continue;
                    }
                    stair(bx, bz, 1, d);
                    above(x, z, stone, 1);
                    stair(x, z, 2, d);
                } else {
                    stair(x, z, 1, d);
                }
                above(nx, nz, air);
                above(nx, nz, air, 2);
                return;
            }
        });
    }

    void plant_flowers(int f, const FieldPlan& field, std::initializer_list<std::string_view> kinds, int period, int path_from, auto bare) {
        std::vector<BlockId> flowers;
        for (const std::string_view kind : kinds) {
            flowers.push_back(w_.id(kind));
        }
        each(f, field, [&](int x, int z) {
            const int r = row(field, x, z);
            if (wrap(r, period) >= path_from) {
                surface(x, z, bare(x, z));
                walkable_.push_back({x, z});
                return;
            }
            surface(x, z, field.climate == Climate::dry ? coarse_ : grass_);
            const auto band = static_cast<std::size_t>(wrap(static_cast<int>(std::floor(static_cast<double>(r) / period)), static_cast<int>(flowers.size())));
            above(x, z, flowers[band]);
        });
    }

    // Two rows of cane to each hidden furrow of water, which cane cannot live without. It is as tall as it can get.
    void plant_maize(int f, const FieldPlan& field) {
        const BlockId cane = w_.id("sugar_cane[age=0]"), lid = w_.id("moss_carpet");
        each(f, field, [&](int x, int z) {
            if (wrap(row(field, x, z), 3) == 0 && holds_water(x, z)) {
                wet_(x, z) = 1;
                surface(x, z, water_);
                above(x, z, lid);
            }
        });
        each(f, field, [&](int x, int z) {
            if (wet_(x, z) == 1) {
                return;
            }
            surface(x, z, coarse_);
            const bool watered = std::ranges::any_of(all_dirs, [&](Dir d) { return in(f, x + dx(d), z + dz(d)) && wet_(x + dx(d), z + dz(d)) == 1 && top(x + dx(d), z + dz(d)) == top(x, z); });
            if (watered) {
                for (int k = 1; k <= 3; ++k) {
                    above(x, z, cane, k);
                }
            } else {
                above(x, z, "tall_grass[half=lower]");
                above(x, z, "tall_grass[half=upper]", 2);
            }
        });
    }

    void plant_gourds(int f, const FieldPlan& field, std::string_view fruit, bool channels) {
        irrigate(f, field, channels, "moss_carpet");
        const Dir to = across(field);
        const BlockId gourd = w_.id(fruit), stem = w_.id("attached_" + std::string(fruit) + "_stem[facing=" + std::string(name_of(to)) + "]");
        each(f, field, [&](int x, int z) {
            if (wet_(x, z) == 1) {
                return;
            }
            const int r = wrap(row(field, x, z), 4), s = along(field, x, z);
            const auto bears = [&](int a, int b) {
                return in(f, a, b) && wet_(a, b) == 2 && in(f, a + dx(to), b + dz(to)) && wet_(a + dx(to), b + dz(to)) != 1 && top(a, b) == top(a + dx(to), b + dz(to)) && roll(a, b, 3) < 0.62;
            };
            if (r == 1 && bears(x, z)) {
                surface(x, z, soil_);
                above(x, z, stem);
            } else if (r == 2 && bears(x - dx(to), z - dz(to))) {
                surface(x, z, coarse_);
                above(x, z, gourd);
            } else {
                surface(x, z, r == 0 || r == 3 ? coarse_ : grass_);
                if (r != 0 && roll(x, z, 4) < 0.55) {
                    above(x, z, wrap(s, 3) == 0 ? fern_ : short_grass_);
                } else {
                    walkable_.push_back({x, z});
                }
            }
        });
    }

    // Shallow basins between low banks. Rice stands in the water; cranberries float on it at harvest.
    void flood(int f, const FieldPlan& field) {
        const bool rice = field.crop == Crop::rice;
        const BlockId bank = w_.id("packed_mud"), bed = w_.id("clay"), berries = w_.id("red_carpet");
        each(f, field, [&](int x, int z) {
            const bool bund = wrap(row(field, x, z), 13) == 0 || wrap(along(field, x, z), 21) == 0;
            if (bund || !holds_water(x, z)) {
                surface(x, z, roll(x, z, 1) < 0.5 ? bank : grass_);
                walkable_.push_back({x, z});
                return;
            }
            w_.set(wx(x), top(x, z) - 1, wz(z), bed);
            surface(x, z, water_);
            if (rice) {
                if (wrap(row(field, x, z), 2) == 0 && roll(x, z, 2) < 0.9) {
                    surface(x, z, w_.id("small_dripleaf[facing=north,half=lower,waterlogged=true]"));
                    above(x, z, "small_dripleaf[facing=north,half=upper,waterlogged=false]");
                }
            } else if (noise2(field.seed, wx(x) / 6.0, wz(z) / 6.0) > 0.42) {
                above(x, z, berries);
            }
        });
    }

    void plant_vines(int f, const FieldPlan& field, auto bare, auto green) {
        const std::array leaves{w_.id("oak_leaves[persistent=true]"), w_.id("azalea_leaves[persistent=true]"), w_.id("flowering_azalea_leaves[persistent=true]")};
        const BlockId post = w_.id("spruce_fence");
        each(f, field, [&](int x, int z) {
            const int r = wrap(row(field, x, z), 3), s = along(field, x, z);
            if (r != 0 || wrap(s, 25) < 2) {  // a path across the rows now and then
                surface(x, z, r == 1 ? bare(x, z) : green(x, z));
                walkable_.push_back({x, z});
                return;
            }
            surface(x, z, coarse_);
            if (wrap(s, 6) == 0) {
                above(x, z, post);
                above(x, z, post, 2);
                return;
            }
            const double kind = roll(x, z, 5);
            above(x, z, leaves[kind < 0.62 ? 0 : kind < 0.8 ? 1 : 2]);
            above(x, z, leaves[roll(x, z, 6) < 0.85 ? 0 : 1], 2);
        });
    }

    void plant_hops(int f, const FieldPlan& field, auto bare) {
        const BlockId pole = w_.id("stripped_spruce_log[axis=y]"), beam = w_.id(field.turned ? "stripped_spruce_log[axis=x]" : "stripped_spruce_log[axis=z]");
        const BlockId bine = w_.id("jungle_leaves[persistent=true]"), ripe = w_.id("azalea_leaves[persistent=true]");
        constexpr int kTall = 5;
        each(f, field, [&](int x, int z) {
            const int r = wrap(row(field, x, z), 4), s = wrap(along(field, x, z), 6);
            surface(x, z, r == 0 ? coarse_ : r == 2 ? bare(x, z) : grass_);
            if (r != 0) {
                walkable_.push_back({x, z});
                return;
            }
            above(x, z, beam, kTall);
            for (int k = 1; k < kTall; ++k) {
                if (s == 0) {
                    above(x, z, pole, k);
                } else if (s % 2 == 0 && (k > 1 || roll(x, z, 2) < 0.7)) {
                    above(x, z, roll(x, z, 6 + k) < 0.75 ? bine : ripe, k);
                }
            }
        });
    }

    // ---- Trees in rows ----

    void plant_grove(int f, const FieldPlan& field, auto green) {
        each(f, field, [&](int x, int z) {
            surface(x, z, green(x, z));
            if (roll(x, z, 2) < 0.12) {
                above(x, z, field.climate == Climate::dry ? dry_grass_ : short_grass_);
            }
        });
        const int apart = field.crop == Crop::dates ? 8 : field.crop == Crop::olives ? 7 : 6;
        const int sort = static_cast<int>((field.seed >> 5) % 4);
        each(f, field, [&](int x, int z) {
            bool room = wrap(row(field, x, z), apart) == apart / 2 && wrap(along(field, x, z), apart) == apart / 2;
            for (int b = -2; b <= 2 && room; ++b) {
                for (int a = -2; a <= 2 && room; ++a) {
                    room = in(f, x + a, z + b) && std::abs(top(x + a, z + b) - top(x, z)) <= 3;
                }
            }
            if (!room || roll(x, z, 8) < 0.05) {
                return;
            }
            Rng own(hash_at(field.seed, wx(x), 0, wz(z)));
            surface(x, z, coarse_);
            if (field.crop == Crop::dates) {
                palm(x, z, own);
            } else {
                fruit_tree(x, z, field.crop == Crop::olives ? 4 : field.climate == Climate::dry ? 5 : sort, own);
            }
        });
        each(f, field, [&](int x, int z) {
            if (w_.get(wx(x), top(x, z) + 1, wz(z)) == air) {
                walkable_.push_back({x, z});
            }
        });
    }

    void fruit_tree(int x, int z, int sort, Rng& own) {
        struct Sort {
            std::string_view wood, leaves, fruit;
        };
        static constexpr std::array kSorts{Sort{"oak", "oak", "red_poplar"},      Sort{"birch", "birch", "yellow_poplar"}, Sort{"cherry", "cherry", "cherry"},
                                           Sort{"dark_oak", "oak", "orange_poplar"}, Sort{"oak", "acacia", "azalea"},      Sort{"oak", "jungle", "orange_poplar"}};
        const Sort& s = kSorts[static_cast<std::size_t>(sort)];
        const auto leaf = [&](std::string_view of) { return w_.id(std::string(of) + "_leaves[persistent=true]"); };
        const BlockId crown = leaf(s.leaves), fruit = leaf(s.fruit), trunk = w_.id(std::string(s.wood) + "_log[axis=y]");
        const bool olive = sort == 4;
        const int stem = olive ? 2 : own.pick(2, 3);
        const double wide = own.range(1.9, 2.4), tall = own.range(1.4, 1.9);
        const std::uint64_t shape = own.bits();
        for (int k = 1; k <= stem + 1; ++k) {
            above(x, z, trunk, k);
        }
        for (int k = stem; k <= stem + 4; ++k) {
            for (int b = -2; b <= 2; ++b) {
                for (int a = -2; a <= 2; ++a) {
                    const double e = (a * a + b * b) / (wide * wide) + (k - stem - 1.6) * (k - stem - 1.6) / (tall * tall);
                    if (e < 0.8 + 0.35 * unit_at(shape, a, k, b)) {
                        w_.set_if_air(wx(x) + a, top(x, z) + k, wz(z) + b, unit_at(shape, a, k + 9, b) < 0.13 ? fruit : crown);
                    }
                }
            }
        }
        // Now and then somebody is picking here: a ladder against the trunk, and crates.
        if (own.chance(0.12)) {
            const Dir d = own.of(all_dirs);
            const int lx = x + dx(d), lz = z + dz(d);
            if (top(lx, lz) == top(x, z)) {
                for (int k = 1; k <= stem; ++k) {
                    above(lx, lz, "ladder[facing=" + std::string(name_of(d)) + ",waterlogged=false]", k);
                }
                const Dir e = turn(d, 1);
                above(x + dx(e), z + dz(e), own.chance(0.5) ? "barrel[facing=up,open=false]" : "composter[level=6]");
            }
        }
    }

    void palm(int x, int z, Rng& own) {
        const BlockId trunk = w_.id("jungle_log[axis=y]"), frond = w_.id("jungle_leaves[persistent=true]"), dates = w_.id("orange_poplar_leaves[persistent=true]");
        const int tall = own.pick(6, 9);
        for (int k = 1; k <= tall; ++k) {
            above(x, z, trunk, k);
        }
        above(x, z, frond, tall + 1);
        for (int b = -1; b <= 1; ++b) {
            for (int a = -1; a <= 1; ++a) {
                if (a == 0 && b == 0) {
                    continue;
                }
                const int reach = a != 0 && b != 0 ? 2 : 3;
                for (int k = 1; k <= reach; ++k) {
                    const int drop = k == reach ? 1 : 0;
                    w_.set_if_air(wx(x) + a * k, top(x, z) + tall + 1 - drop, wz(z) + b * k, frond);
                    if (drop != 0) {
                        w_.set_if_air(wx(x) + a * k, top(x, z) + tall + 1, wz(z) + b * k, reach == 3 ? air : frond);
                    }
                }
            }
        }
        for (const Dir d : all_dirs) {
            if (own.chance(0.6)) {
                w_.set_if_air(wx(x) + dx(d), top(x, z) + tall, wz(z) + dz(d), dates);
            }
        }
    }

    // ---- Grass ----

    void scatter_bales(int f, const FieldPlan& field) {
        const bool wrapped = field.owner == FarmKind::dairy && (field.seed & 8) != 0;
        const BlockId flat = w_.id(wrapped ? "white_wool" : field.turned ? "hay_block[axis=z]" : "hay_block[axis=x]");
        each(f, field, [&](int x, int z) {
            const int r = row(field, x, z), s = along(field, x, z);
            const int line = static_cast<int>(std::floor(r / 8.0));
            if (wrap(r, 8) != 4 || wrap(s + line * 5, 11) != 0 || hash_at(field.seed, line, 0, s) % 5 == 0) {
                return;
            }
            above(x, z, flat);
            if (hash_at(field.seed, line, 1, s) % 6 == 0 && in(f, x + 1, z) && top(x + 1, z) == top(x, z)) {
                above(x + 1, z, flat);
                above(x, z, flat, 2);
            }
        });
    }

    void lay_pasture(int f, const FieldPlan& field, auto green) {
        const bool cold = field.climate == Climate::cold;
        static constexpr std::array kFlowers{"dandelion", "oxeye_daisy", "azure_bluet", "poppy"};
        const BlockId flower = w_.id(kFlowers[(field.seed >> 9) % kFlowers.size()]);
        each(f, field, [&](int x, int z) {
            surface(x, z, green(x, z));
            const double r = roll(x, z, 2);
            if (r < 0.16) {
                above(x, z, field.climate == Climate::dry ? dry_grass_ : cold ? fern_ : short_grass_);
            } else if (r > 0.985 && !cold && field.climate != Climate::dry) {
                above(x, z, flower);
            }
        });
        // Furniture stands near the middle: a trough, a rack of hay, one old tree for shade, and a shelter in big meadows.
        Rng own(field.seed);
        const auto spot = [&](int reach) -> std::pair<int, int> {
            for (int attempt = 0; attempt < 40; ++attempt) {
                const int x = own.pick(field.box.x0, field.box.x1), z = own.pick(field.box.z0, field.box.z1);
                bool room = true;
                for (int b = -reach; b <= reach && room; ++b) {
                    for (int a = -reach; a <= reach && room; ++a) {
                        room = in(f, x + a, z + b) && top(x + a, z + b) == top(x, z) && busy_(x + a, z + b) == 0;
                    }
                }
                if (room) {
                    return {x, z};
                }
            }
            return {-1, -1};
        };
        const auto claim = [&](int x, int z, int reach) {
            for (int b = -reach; b <= reach; ++b) {
                for (int a = -reach; a <= reach; ++a) {
                    busy_(x + a, z + b) = 1;
                    for (int k = 1; k <= 2; ++k) {
                        above(x + a, z + b, air, k);
                    }
                }
            }
        };
        if (field.size > 700) {
            if (const auto [x, z] = spot(3); x >= 0) {
                claim(x, z, 3);
                shelter(x, z, turn(Dir::south, own.pick(0, 3)));
            }
        }
        if (const auto [x, z] = spot(1); x >= 0) {
            claim(x, z, 1);
            above(x, z, cold ? "composter[level=3]" : "water_cauldron[level=3]");
            above(x + 1, z, cold ? "composter[level=3]" : "water_cauldron[level=3]");
            above(x - 1, z, "hay_block[axis=x]");
        }
        if (field.climate != Climate::dry && own.chance(0.7)) {
            if (const auto [x, z] = spot(2); x >= 0) {
                claim(x, z, 0);
                grow_tree(w_, wx(x), top(x, z) + 1, wz(z), cold ? Tree::spruce : Tree::oak, Rng(own.bits()));
            }
        }
        if (field.owner == FarmKind::hill || field.climate == Climate::cold) {
            for (int i = 0; i < 4; ++i) {
                if (const auto [x, z] = spot(1); x >= 0) {
                    claim(x, z, 0);
                    above(x, z, i % 2 == 0 ? "mossy_cobblestone" : "andesite");
                }
            }
        }
        Pasture pasture{beast_for(field, own), 0, {}};
        each(f, field, [&](int x, int z) {
            if (busy_(x, z) == 0) {
                pasture.ground.push_back({wx(x), top(x, z) + 1, wz(z)});
            }
        });
        pasture.head = std::clamp(static_cast<int>(pasture.ground.size()) / (pasture.kind == Beast::sheep ? 55 : 90), 2, 16);
        farms_.pastures.push_back(std::move(pasture));
    }

    static Beast beast_for(const FieldPlan& field, Rng& own) {
        if (field.climate == Climate::dry) {
            return own.chance(0.6) ? Beast::goat : Beast::donkey;
        }
        switch (field.owner) {
            case FarmKind::dairy: return Beast::cow;
            case FarmKind::hill: return Beast::sheep;
            default: return own.chance(0.4) ? Beast::cow : own.chance(0.6) ? Beast::sheep : Beast::horse;
        }
    }

    // Open to one side, with straw on the ground.
    void shelter(int x, int z, Dir open) {
        const Dir side = turn(open, 1);
        for (int v = -1; v <= 2; ++v) {
            for (int u = -2; u <= 2; ++u) {
                const int a = x + dx(side) * u - dx(open) * v, b = z + dz(side) * u - dz(open) * v;
                const bool post = std::abs(u) == 2 && v == -1, wall = v == 2 || (std::abs(u) == 2 && v > -1);
                for (int k = 1; k <= 3; ++k) {
                    above(a, b, post ? w_.id("spruce_log[axis=y]") : wall && k < 3 ? w_.id("spruce_planks") : wall ? w_.id("spruce_fence") : air, k);
                }
                above(a, b, v < 1 ? "dark_oak_slab[type=top]" : "dark_oak_slab[type=bottom]", v < 1 ? 4 : 4);
            }
        }
    }

    void stand_scarecrow(int f, const FieldPlan& field) {
        const int cx = (field.box.x0 + field.box.x1) / 2, cz = (field.box.z0 + field.box.z1) / 2;
        for (int ring = 0; ring < 6; ++ring) {
            for (int b = -ring; b <= ring; ++b) {
                for (int a = -ring; a <= ring; ++a) {
                    const int x = cx + a, z = cz + b;
                    if (!in(f, x, z) || wet_(x, z) != 2 || w_.get(wx(x), top(x, z) + 1, wz(z)) == w_.id("pumpkin") || w_.get(wx(x), top(x, z) + 1, wz(z)) == w_.id("melon")) {
                        continue;
                    }
                    const BlockId here = w_.get(wx(x), top(x, z) + 1, wz(z));
                    if (w_.state(here).contains("attached")) {
                        continue;
                    }
                    surface(x, z, coarse_);
                    above(x, z, "oak_fence");
                    above(x, z, "hay_block[axis=y]", 2);
                    above(x, z, (field.seed & 32) != 0 ? "carved_pumpkin[facing=south]" : "carved_pumpkin[facing=west]", 3);
                    std::erase(walkable_, std::pair{x, z});
                    return;
                }
            }
        }
    }

    // ---- Round the fields ----

    Border border_between(int own, int other) const {
        const FieldPlan& field = p_.fields[static_cast<std::size_t>(own)];
        const bool grazed = field.crop == Crop::pasture || (other >= 0 && p_.fields[static_cast<std::size_t>(other)].crop == Crop::pasture);
        const std::uint64_t pick = hash_at(l_.atlas.seed(), std::min(own, other), 13, std::max(own, other)) >> 20;
        const double r = static_cast<double>(pick % 1000) / 1000;
        if (field.climate == Climate::dry) {
            return grazed || r < 0.5 ? Border::wall : r < 0.7 ? Border::windbreak : Border::balk;
        }
        if (field.climate == Climate::cold) {
            return r < 0.6 || !grazed ? Border::fence : Border::wall;
        }
        switch (field.owner) {
            case FarmKind::hill: return r < 0.85 ? Border::wall : grazed ? Border::hedge : Border::balk;
            case FarmKind::grain: return grazed ? Border::fence : r < 0.35 ? Border::balk : r < 0.6 ? Border::ditch : Border::hedge;
            case FarmKind::dairy: return grazed ? (r < 0.6 ? Border::fence : Border::hedge) : r < 0.3 ? Border::ditch : Border::hedge;
            default: return r < 0.55 ? Border::hedge : grazed ? (r < 0.8 ? Border::fence : Border::wall) : r < 0.75 ? Border::ditch : r < 0.88 ? Border::wall : Border::balk;
        }
    }

    int neighbour_of(int x, int z) const {
        for (const Dir d : all_dirs) {
            const int a = x + dx(d), b = z + dz(d);
            if (Map<int>::inside(a, b) && p_.field(a, b) != p_.field(x, z)) {
                return p_.field(a, b);
            }
        }
        return -1;
    }

    void border(int x, int z) {
        const int own = p_.field(x, z);
        const FieldPlan& field = p_.fields[static_cast<std::size_t>(own)];
        const bool dry = field.climate == Climate::dry;
        const double r = roll(x, z, 11);
        surface(x, z, dry ? dry_ground_.at(wx(x), 0, wz(z)) : grass_);
        switch (border_between(own, neighbour_of(x, z))) {
            case Border::hedge: {
                const bool blossom = (field.seed & 64) != 0;
                above(x, z, r < 0.08 && blossom ? "flowering_azalea_leaves[persistent=true]" : r < 0.35 ? "azalea_leaves[persistent=true]" : "oak_leaves[persistent=true]");
                if (roll(x, z, 12) < 0.6) {
                    above(x, z, "oak_leaves[persistent=true]", 2);
                }
                if (roll(x, z, 13) < 0.022) {
                    hedge_trees_.push_back({x, z});
                }
                break;
            }
            case Border::wall:
                above(x, z, dry ? (r < 0.6 ? "sandstone_wall" : "mud_brick_wall") : r < 0.6 ? "cobblestone_wall" : r < 0.85 ? "mossy_cobblestone_wall" : "andesite_wall");
                break;
            case Border::fence: above(x, z, field.climate == Climate::cold ? "spruce_fence" : "oak_fence"); break;
            case Border::ditch:
                if (holds_water(x, z)) {
                    surface(x, z, water_);
                    break;
                }
                [[fallthrough]];
            case Border::balk:
                if (r < 0.5) {
                    above(x, z, dry ? dry_grass_ : short_grass_);
                } else if (r < 0.62 && !dry) {
                    above(x, z, r < 0.56 ? "oxeye_daisy" : "poppy");
                }
                break;
            case Border::windbreak:
                above(x, z, "sandstone_wall");
                if (wrap(wx(x) + wz(z), 5) == 0 && roll(x, z, 14) < 0.8) {
                    const int tall = 5 + static_cast<int>(roll(x, z, 15) * 4);
                    for (int k = 1; k <= tall; ++k) {
                        above(x, z, k < 3 ? "spruce_log[axis=y]" : "spruce_leaves[persistent=true]", k);
                    }
                }
                break;
        }
    }

    void gate(int x, int z) {
        const bool cold = p_.fields[static_cast<std::size_t>(p_.field(x, z))].climate == Climate::cold;
        surface(x, z, coarse_);
        above(x, z, std::string(cold ? "spruce" : "oak") + "_fence_gate[facing=" + (p_.part(x, z) == Part::gate_x ? "east" : "south") + ",in_wall=false,open=false,powered=false]");
        above(x, z, air, 2);
    }

    // ---- For the workers ----

    void note_work(const FieldPlan& field) {
        FarmField out{field.crop, wx(field.box.x0), wz(field.box.z0), wx(field.box.x1), wz(field.box.z1), {}};
        const auto kinds = [&]() -> std::vector<FarmWork> {
            using enum Crop;
            switch (field.crop) {
                case pasture: return {FarmWork::herding};
                case mown: return {FarmWork::turning_hay, FarmWork::forking_hay};
                case ploughed: return {FarmWork::ploughing, FarmWork::sowing};
                case stubble: return {FarmWork::forking_hay};
                case green_corn: return {FarmWork::weeding, FarmWork::watering};
                case orchard: case olives: case dates: case berries: case cranberries: return {FarmWork::picking, FarmWork::pruning};
                case vines: case hops: return {FarmWork::picking, FarmWork::pruning};
                default: return {FarmWork::harvesting, FarmWork::weeding};
            }
        }();
        if (field.crop == Crop::pasture) {
            const auto& ground = farms_.pastures.back().ground;
            for (std::size_t i = 0; i < 2 && !ground.empty(); ++i) {
                out.work.push_back({kinds[0], ground[(i * 2 + 1) * ground.size() / 4], Dir::south});
            }
        } else {
            for (std::size_t i = 0; i < kWorkPlaces && !walkable_.empty(); ++i) {
                const auto [x, z] = walkable_[(2 * i + 1) * walkable_.size() / (2 * kWorkPlaces)];
                if (w_.state(w_.get(wx(x), top(x, z) + 1, wz(z))).contains("hay_block") || w_.state(w_.get(wx(x), top(x, z) + 1, wz(z))).contains("wool")) {
                    continue;
                }
                out.work.push_back({kinds[i % kinds.size()], {wx(x), top(x, z) + 1, wz(z)}, i % 2 == 0 ? across(field) : opposite(across(field))});
            }
        }
        farms_.fields.push_back(std::move(out));
    }

    World& w_;
    const FarmLand& l_;
    const FarmPlan& p_;
    Farms& farms_;
    BlockId grass_, moss_, coarse_, soil_, water_, short_grass_, fern_, dry_grass_, packed_mud_, smooth_sandstone_;
    Mix lane_, dry_ground_;
    Map<unsigned char> wet_, busy_;
    std::vector<std::pair<int, int>> walkable_, hedge_trees_;
};

}  // namespace

void plant_fields(World& world, const FarmLand& land, const FarmPlan& plan, Farms& farms) { Planter(world, land, plan, farms).run(); }
