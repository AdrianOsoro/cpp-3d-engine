#include <algorithm>
#include <array>
#include <format>
#include <initializer_list>

#include "validate/scene.hpp"

namespace {

using Names = std::initializer_list<std::string_view>;
bool one_of(std::string_view name, Names names) { return std::ranges::find(names, name) != names.end(); }
bool ends_with_any(std::string_view name, Names ends) {
    return std::ranges::any_of(ends, [&](std::string_view end) { return name.ends_with(end); });
}

// What a block needs in order to stay as it was built.
enum class Need : std::uint8_t {
    soil, dry_soil, crop, cactus, cane, lily, bamboo, mushroom, cocoa,  // plants
    under_whole, under_middle, under_solid, under_any,                 // something to stand on
    over_whole, over_middle, hanging_vine, climbing_vine,              // or to hang from
    behind_whole, behind_solid, attached, faces, bell,                 // or to be fixed to
    door, bed, tall, leaves, fall, powder, copper, coral, farmland, path, grass, bare_dirt, lamp, fire, sapling, daylight, dripstone,
};

bool is_earth(std::string_view n) {
    return one_of(n, {"grass_block", "dirt", "coarse_dirt", "podzol", "moss_block", "farmland", "mycelium", "rooted_dirt", "mud", "muddy_mangrove_roots", "pale_moss_block"});
}
bool is_sand(std::string_view n) { return one_of(n, {"sand", "red_sand", "suspicious_sand"}); }

std::vector<Need> needs_of(const Block& b) {
    const std::string_view n = b.state.name;
    std::vector<Need> needs;
    const auto need = [&](Need what) { needs.push_back(what); };
    const bool tall = one_of(n, {"tall_grass", "large_fern", "sunflower", "lilac", "rose_bush", "peony", "pitcher_plant", "tall_seagrass", "small_dripleaf"});
    if (tall) {
        need(Need::tall);
    }
    if (!n.starts_with("potted_")) {
        const bool lower = !tall || b.state.get("half", "lower") == "lower";
        if (lower && (one_of(n, {"short_grass", "fern", "bush", "firefly_bush", "poppy", "dandelion", "cornflower", "oxeye_daisy", "azure_bluet", "allium", "blue_orchid",
                                 "lily_of_the_valley", "torchflower", "open_eyeblossom", "closed_eyeblossom", "golden_dandelion", "pink_petals", "wildflowers",
                                 "sweet_berry_bush", "tall_grass", "large_fern", "sunflower", "lilac", "rose_bush", "peony", "pitcher_plant"}) ||
                      n.ends_with("_tulip") || (n.ends_with("_sapling") && n != "bamboo_sapling"))) {
            need(Need::soil);
        }
        if (n.ends_with("_sapling")) {
            need(Need::sapling);
        }
        if (one_of(n, {"dead_bush", "short_dry_grass", "tall_dry_grass", "red_shrub"})) {
            need(Need::dry_soil);
        }
        if (one_of(n, {"wheat", "carrots", "potatoes", "beetroots", "melon_stem", "pumpkin_stem", "attached_melon_stem", "attached_pumpkin_stem", "torchflower_crop", "pitcher_crop"})) {
            need(Need::crop);
        }
        if (n == "brown_mushroom" || n == "red_mushroom") {
            need(Need::mushroom);
        }
    }
    if (n == "cactus") {
        need(Need::cactus);
    } else if (n == "sugar_cane") {
        need(Need::cane);
    } else if (n == "lily_pad") {
        need(Need::lily);
    } else if (n == "bamboo" || n == "bamboo_sapling") {
        need(Need::bamboo);
    } else if (n == "cocoa") {
        need(Need::cocoa);
    } else if (n == "leaf_litter" || n == "sea_pickle" || n == "seagrass" || n == "rail" || n.ends_with("_rail") || n == "repeater" || n == "comparator" || n == "redstone_wire" ||
               (n == "tall_seagrass" && b.state.get("half") == "lower") || (n == "snow" && b.state.get("layers", "1") != "8")) {
        need(Need::under_whole);
    } else if (n == "kelp" || n == "kelp_plant" || n.starts_with("twisting_vines")) {
        need(Need::climbing_vine);
    } else if (n.starts_with("cave_vines") || n.starts_with("weeping_vines") || n == "pale_hanging_moss") {
        need(Need::hanging_vine);
    } else if (n == "spore_blossom" || n == "hanging_roots") {
        need(Need::over_whole);
    } else if (one_of(n, {"torch", "soul_torch", "redstone_torch", "copper_torch", "candle"}) || n.ends_with("_candle") || n.ends_with("_plate")) {
        need(Need::under_middle);
    } else if (n.ends_with("lantern") && n != "sea_lantern" && n != "jack_o_lantern") {
        need(b.state.get("hanging", "false") == "true" ? Need::over_middle : Need::under_middle);
    } else if (ends_with_any(n, {"_wall_banner", "_wall_sign"})) {
        need(Need::behind_solid);
    } else if (n.ends_with("_wall_hanging_sign")) {
        // Stays wherever it is.
    } else if (n.ends_with("_hanging_sign")) {
        need(Need::over_middle);
    } else if (n.ends_with("_sign") || n.ends_with("_banner") || n == "cake" || n.ends_with("candle_cake")) {
        need(Need::under_solid);
    } else if (n.ends_with("_carpet")) {
        need(Need::under_any);
    } else if (n == "ladder" || n.ends_with("wall_torch") || n == "tripwire_hook") {
        need(Need::behind_whole);
    } else if (n == "lever" || n.ends_with("_button")) {
        need(Need::attached);
    } else if (n == "vine" || n == "glow_lichen" || n == "resin_clump" || n == "sculk_vein") {
        need(Need::faces);
    } else if (n == "bell") {
        need(Need::bell);
    } else if (n == "pointed_dripstone" || n == "sulfur_spike") {
        need(Need::dripstone);
    } else if (n.ends_with("_door")) {
        need(Need::door);
    } else if (n.ends_with("_bed")) {
        need(Need::bed);
    } else if (b.leaves) {
        need(Need::leaves);
    } else if (is_sand(n) || n == "gravel" || n == "suspicious_gravel" || n.ends_with("anvil") || n == "dragon_egg") {
        need(Need::fall);
    } else if (n.ends_with("_concrete_powder")) {
        need(Need::fall);
        need(Need::powder);
    } else if (n == "farmland") {
        need(Need::farmland);
    } else if (n == "dirt_path") {
        need(Need::path);
    } else if (one_of(n, {"grass_block", "podzol", "mycelium"})) {
        need(Need::grass);
    } else if (n == "dirt") {
        need(Need::bare_dirt);
    } else if (n == "redstone_lamp" && b.state.get("lit") == "true") {
        need(Need::lamp);
    } else if (n == "fire" || n == "soul_fire") {
        need(Need::fire);
    } else if (n == "daylight_detector") {
        need(Need::daylight);
    }
    if ((n.contains("copper") || n.ends_with("lightning_rod")) && !n.starts_with("waxed_") && !n.starts_with("oxidized_") && !n.ends_with("_ore") && !n.starts_with("raw_") &&
        !n.ends_with("torch")) {
        need(Need::copper);
    }
    if (n.contains("_coral") && !n.starts_with("dead_")) {
        need(Need::coral);
    }
    return needs;
}

constexpr std::array<Vec3, 6> kAround{Vec3{0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};  // in the order of Side
constexpr std::array<std::string_view, 6> kSideNames{"north", "east", "south", "west", "up", "down"};

class Still {
public:
    Still(const Scene& scene, std::vector<Problem>& out) : s_(scene), out_(out) {
        for (const Block& b : scene.blocks) {
            needs_.push_back(needs_of(b));
        }
    }

    void run() {
        s_.each_block([&](int x, int y, int z, BlockId id) {
            for (const Need need : needs_[id]) {
                look(x, y, z, s_.blocks[id], need);
            }
        });
    }

private:
    void report(std::string_view check, int x, int y, int z, std::string detail) { out_.push_back({std::string(check), x, y, z, std::move(detail)}); }

    // Whether the neighbour on this side offers a complete face. Beyond the region nobody knows, so it counts as yes.
    bool face(int x, int y, int z, int side) const {
        const Vec3 d = kAround[static_cast<std::size_t>(side)];
        if (!s_.inside(x + d.x, y + d.y, z + d.z)) {
            return true;
        }
        const int opposite_side = side < 4 ? (side + 2) % 4 : 9 - side;
        return (s_.at(x + d.x, y + d.y, z + d.z).whole >> opposite_side & 1) != 0;
    }
    int behind(const Block& b) const { return (static_cast<int>(dir_of(b.state.get("facing"))) + 2) % 4; }

    void look(int x, int y, int z, const Block& b, Need need) {
        const Block& under = s_.at(x, y - 1, z);
        const Block& over = s_.at(x, y + 1, z);
        const std::string_view n = b.state.name;
        const auto unless = [&](bool fine, std::string_view check, const Block& other) {
            if (!fine) {
                report(check, x, y, z, std::format("{} on {}", n, other.name()));
            }
        };
        switch (need) {
            case Need::soil:
                unless(is_earth(under.name()) || (n.ends_with("azalea") && under.name() == "clay"), "unsupported plant", under);
                break;
            case Need::dry_soil:
                unless(is_earth(under.name()) || is_sand(under.name()) || under.name().ends_with("terracotta"), "unsupported plant", under);
                break;
            case Need::crop:
                unless(under.name() == "farmland", "unsupported plant", under);
                break;
            case Need::bamboo:
                unless(is_earth(under.name()) || is_sand(under.name()) || one_of(under.name(), {"bamboo", "bamboo_sapling", "gravel"}), "unsupported plant", under);
                break;
            case Need::lily:
                unless((under.water && under.flow == 0) || under.name().ends_with("ice"), "unsupported plant", under);
                break;
            case Need::cactus: {
                unless(under.name() == "cactus" || is_sand(under.name()), "unsupported plant", under);
                for (int side = 0; side < 4; ++side) {
                    const Vec3 d = kAround[static_cast<std::size_t>(side)];
                    if (const Block& beside = s_.at(x + d.x, y, z + d.z); beside.solid || beside.lava) {
                        report("unsupported plant", x, y, z, std::format("cactus beside {}", beside.name()));
                        break;
                    }
                }
                break;
            }
            case Need::cane: {
                if (under.name() == "sugar_cane") {
                    break;
                }
                bool wet = false;
                for (int side = 0; side < 4; ++side) {
                    const Vec3 d = kAround[static_cast<std::size_t>(side)];
                    const Block& beside = s_.at(x + d.x, y - 1, z + d.z);
                    wet |= beside.water || beside.name() == "frosted_ice" || !s_.inside(x + d.x, y - 1, z + d.z);
                }
                unless(is_earth(under.name()) || is_sand(under.name()), "unsupported plant", under);
                if (!wet) {
                    report("unsupported plant", x, y, z, "sugar_cane away from water");
                }
                break;
            }
            case Need::mushroom: {
                bool open_sky = true;
                for (int up = y + 1; up < top_y && open_sky; ++up) {
                    open_sky = s_.at(x, up, z).dark == 0;
                }
                unless(one_of(under.name(), {"podzol", "mycelium"}) || (under.cube && !open_sky), "unsupported plant", under);
                break;
            }
            case Need::cocoa: {
                const Vec3 d = kAround[static_cast<std::size_t>(dir_of(b.state.get("facing")))];
                const Block& trunk = s_.at(x + d.x, y, z + d.z);
                unless(trunk.name().contains("jungle_"), "unsupported plant", trunk);
                break;
            }
            case Need::under_whole:
                unless((under.whole & kUp) != 0 || (n == "snow" && under.leaves), "nothing to stand on", under);
                break;
            case Need::under_middle:
                unless((under.centre & kUp) != 0, "nothing to stand on", under);
                break;
            case Need::under_solid:
                unless(under.solid, "nothing to stand on", under);
                break;
            case Need::under_any:
                unless(under.name() != "air", "nothing to stand on", under);
                break;
            case Need::over_whole:
            case Need::over_middle:
                if (((need == Need::over_whole ? over.whole : over.centre) & kDown) == 0) {
                    report("nothing to hang from", x, y, z, std::format("{} under {}", n, over.name()));
                }
                break;
            case Need::hanging_vine: {
                const std::string_view family = n.substr(0, n.find("_vines"));
                if ((over.whole & kDown) == 0 && !(over.name().starts_with(family) && !over.solid)) {
                    report("nothing to hang from", x, y, z, std::format("{} under {}", n, over.name()));
                }
                break;
            }
            case Need::climbing_vine: {
                const std::string_view family = n.starts_with("kelp") ? "kelp" : "twisting";
                unless((under.whole & kUp) != 0 || (under.name().starts_with(family) && !under.solid), "unsupported plant", under);
                break;
            }
            case Need::behind_whole:
            case Need::behind_solid: {
                const int side = behind(b);
                const Vec3 d = kAround[static_cast<std::size_t>(side)];
                const Block& wall = s_.at(x + d.x, y, z + d.z);
                const bool fine = need == Need::behind_whole ? face(x, y, z, side) : wall.solid || !s_.inside(x + d.x, y, z + d.z);
                if (!fine) {
                    report("not fixed to anything", x, y, z, std::format("{} against {}", n, wall.name()));
                }
                break;
            }
            case Need::attached: {
                const auto where = b.state.get("face", "wall");
                const int side = where == "floor" ? 5 : where == "ceiling" ? 4 : behind(b);
                if (!face(x, y, z, side)) {
                    report("not fixed to anything", x, y, z, std::format("{} facing {}", n, b.state.get("facing")));
                }
                break;
            }
            case Need::bell: {
                const auto how = b.state.get("attachment", "floor");
                const bool fine = how == "floor"     ? (under.centre & kUp) != 0
                                  : how == "ceiling" ? (over.centre & kDown) != 0
                                                     : face(x, y, z, static_cast<int>(dir_of(b.state.get("facing"))));
                if (!fine) {
                    report("not fixed to anything", x, y, z, std::format("bell, {}", how));
                }
                break;
            }
            case Need::faces: {
                bool any = false;
                for (int side = 0; side < 6; ++side) {
                    const std::string_view key = kSideNames[static_cast<std::size_t>(side)];
                    if (b.state.get(key, "false") != "true") {
                        continue;
                    }
                    any = true;
                    const Vec3 d = kAround[static_cast<std::size_t>(side)];
                    const bool held = face(x, y, z, side) || s_.at(x + d.x, y + d.y, z + d.z).leaves;
                    const bool from_above = n == "vine" && side < 4 && over.name() == "vine" && over.state.get(key) == "true";
                    if (!held && !from_above) {
                        report("not fixed to anything", x, y, z, std::format("{} against {}", n, s_.at(x + d.x, y + d.y, z + d.z).name()));
                        break;
                    }
                }
                if (!any) {
                    report("not fixed to anything", x, y, z, std::format("{} with no side set", n));
                }
                break;
            }
            case Need::dripstone: {
                const bool up = b.state.get("vertical_direction", "up") == "up";
                const Block& root = up ? under : over;
                if (!(root.name() == n && root.state.get("vertical_direction", "up") == b.state.get("vertical_direction", "up")) && (root.whole & (up ? kUp : kDown)) == 0) {
                    report(up ? "nothing to stand on" : "nothing to hang from", x, y, z, std::format("{} on {}", n, root.name()));
                }
                break;
            }
            case Need::door: {
                const bool lower = b.state.get("half", "lower") == "lower";
                const Block& other = lower ? over : under;
                const bool pair = other.name() == n && other.state.get("half", "lower") == (lower ? "upper" : "lower") && other.state.get("facing") == b.state.get("facing") &&
                                  other.state.get("hinge", "left") == b.state.get("hinge", "left") && other.state.get("open", "false") == b.state.get("open", "false");
                if (!pair) {
                    report("half a block missing", x, y, z, std::format("{} half of {} next to {}", lower ? "lower" : "upper", n, other.name()));
                } else if (lower) {
                    unless((under.whole & kUp) != 0, "nothing to stand on", under);
                }
                break;
            }
            case Need::tall: {
                const bool lower = b.state.get("half", "lower") == "lower";
                const Block& other = lower ? over : under;
                if (other.name() != n || other.state.get("half", "lower") == b.state.get("half", "lower")) {
                    report("half a block missing", x, y, z, std::format("{} half of {} next to {}", lower ? "lower" : "upper", n, other.name()));
                }
                break;
            }
            case Need::bed: {
                const bool foot = b.state.get("part", "foot") == "foot";
                const Dir facing = dir_of(b.state.get("facing"));
                const Dir to = foot ? facing : opposite(facing);
                const Block& other = s_.at(x + dx(to), y, z + dz(to));
                if (s_.inside(x + dx(to), y, z + dz(to)) &&
                    (other.name() != n || (other.state.get("part", "foot") == "foot") == foot || dir_of(other.state.get("facing")) != facing)) {
                    report("half a block missing", x, y, z, std::format("{} of {} next to {}", foot ? "foot" : "head", n, other.name()));
                }
                break;
            }
            case Need::leaves:
                if (b.state.get("persistent", "false") != "true" && b.state.get("distance", "7") == "7") {
                    report("leaves will decay", x, y, z, std::string(n));
                }
                break;
            case Need::fall:
                if (y > bottom_y && (under.replaceable || under.name() == "fire")) {
                    report("block will fall", x, y, z, std::format("{} over {}", n, under.name()));
                }
                break;
            case Need::powder:
                for (const Vec3 d : kAround) {
                    if (s_.at(x + d.x, y + d.y, z + d.z).water) {
                        report("powder will set", x, y, z, std::string(n));
                        break;
                    }
                }
                break;
            case Need::copper:
                report("copper will weather", x, y, z, std::string(n));
                break;
            case Need::daylight:
                report("reacts to daylight", x, y, z, std::string(n));
                break;
            case Need::sapling:
                report("sapling will grow", x, y, z, std::string(n));
                break;
            case Need::coral: {
                bool wet = b.water;
                for (const Vec3 d : kAround) {
                    wet |= s_.at(x + d.x, y + d.y, z + d.z).water;
                }
                if (!wet) {
                    report("coral will die", x, y, z, std::string(n));
                }
                break;
            }
            case Need::farmland: {
                constexpr int kReach = 4;
                bool wet = false;
                for (int dy = 0; dy <= 1 && !wet; ++dy) {
                    for (int dz = -kReach; dz <= kReach && !wet; ++dz) {
                        for (int dx = -kReach; dx <= kReach && !wet; ++dx) {
                            wet = s_.at(x + dx, y + dy, z + dz).water;
                        }
                    }
                }
                if (!wet) {
                    report("farmland will dry out", x, y, z, "no water within 4 blocks");
                }
                if (over.solid && !over.keeps_farmland) {
                    report("soil will change", x, y, z, std::format("farmland under {}", over.name()));
                }
                break;
            }
            case Need::path:
                if (over.solid && !over.name().ends_with("_fence_gate")) {
                    report("soil will change", x, y, z, std::format("dirt_path under {}", over.name()));
                }
                break;
            case Need::grass:
                if ((over.dark & kDown) != 0 || over.dark == kAllSides || (over.water && over.name() == "water")) {
                    report("soil will change", x, y, z, std::format("{} under {}", n, over.name()));
                }
                break;
            case Need::bare_dirt: {
                if (over.dark != 0 || over.water || over.solid) {
                    break;
                }
                // Grass spreads one block sideways, up one, and down three.
                for (int dy = -1; dy <= 3; ++dy) {
                    for (int dz = -1; dz <= 1; ++dz) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            if (s_.at(x + dx, y + dy, z + dz).name() == "grass_block" && !s_.at(x + dx, y + dy + 1, z + dz).solid) {
                                report("soil will change", x, y, z, "bare dirt beside grass_block");
                                return;
                            }
                        }
                    }
                }
                break;
            }
            case Need::lamp: {
                bool powered = false;
                for (const Vec3 d : kAround) {
                    const Block& beside = s_.at(x + d.x, y + d.y, z + d.z);
                    powered |= beside.name() == "redstone_block" || beside.state.get("powered") == "true" || beside.name().starts_with("redstone_torch");
                }
                if (!powered) {
                    report("lamp will go out", x, y, z, "redstone_lamp without power");
                }
                break;
            }
            case Need::fire:
                unless(one_of(under.name(), {"netherrack", "magma_block", "soul_sand", "soul_soil"}), "fire will burn out or spread", under);
                break;
        }
    }

    const Scene& s_;
    std::vector<Problem>& out_;
    std::vector<std::vector<Need>> needs_;
};

}  // namespace

void check_states(const Scene& scene, const BlockBook& book, std::vector<Problem>& out) {
    std::vector<std::string> complaints;
    std::vector<bool> told(scene.blocks.size());
    bool any = false;
    for (const Block& b : scene.blocks) {
        complaints.push_back(book.complaint(b.state));
        any |= !complaints.back().empty();
    }
    if (!any) {
        return;
    }
    // One place for each bad state is enough; states that are only in the palette are refused by the server as well.
    scene.each_block([&](int x, int y, int z, BlockId id) {
        if (!complaints[id].empty() && !told[id]) {
            told[id] = true;
            out.push_back({"unknown block", x, y, z, complaints[id]});
        }
    });
    for (std::size_t id = 0; id < told.size(); ++id) {
        if (!complaints[id].empty() && !told[id]) {
            out.push_back({"unknown block", scene.w.x0(), bottom_y, scene.w.z0(), complaints[id] + " (in the palette, never placed)"});
        }
    }
}

void check_still(const Scene& scene, std::vector<Problem>& out) { Still(scene, out).run(); }

void check_fluids(const Scene& scene, std::vector<Problem>& out) {
    scene.each_block([&](int x, int y, int z, BlockId id) {
        const Block& b = scene.blocks[id];
        if ((!b.water && !b.lava) || y == bottom_y) {
            return;
        }
        const std::string_view fluid = b.lava ? "lava" : "water";
        const Block& under = scene.at(x, y - 1, z);
        if (under.washed && (b.whole & kDown) == 0) {
            out.push_back({"fluid will run out", x, y, z, std::format("{} over {}", fluid, under.name())});
            return;
        }
        // Falling water spreads only where it lands.
        const bool spreads = b.flow == 0 || (b.flow < 7 && !under.water && !under.lava) || (b.flow >= 8 && under.solid);
        for (int side = 0; side < 4; ++side) {
            const Vec3 d = kAround[static_cast<std::size_t>(side)];
            if (!scene.inside(x + d.x, y, z + d.z)) {
                continue;  // check_border looks there
            }
            const Block& beside = scene.at(x + d.x, y, z + d.z);
            if (b.lava ? beside.water : beside.lava) {
                out.push_back({"water meets lava", x, y, z, ""});
                return;
            }
            if (spreads && beside.washed && (b.whole >> side & 1) == 0) {
                out.push_back({"fluid will run out", x, y, z, std::format("{} beside {}", fluid, beside.name())});
                return;
            }
        }
    });
}

void check_top(const Scene& scene, std::vector<Problem>& out) {
    for (int z = scene.w.z0(); z < scene.z1(); ++z) {
        for (int x = scene.w.x0(); x < scene.x1(); ++x) {
            if (scene.w.get(x, top_y - 1, z) != air) {
                out.push_back({"too high", x, top_y - 1, z, scene.at(x, top_y - 1, z).name()});
            }
        }
    }
}
