// Every automatic check must find a planted fault, and must say nothing about the same thing built properly.
#include <algorithm>
#include <functional>
#include <memory>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "core/world.hpp"
#include "validate/border.hpp"
#include "validate/scene.hpp"
#include "validate/validate.hpp"

namespace {

constexpr int kGround = 70;

const BlockBook& book() {
    static const BlockBook all(std::string(PROJECT_DIR) + "/config/block_states.txt");
    return all;
}

// Level stone with grass on top, away from the origin so that mixed-up coordinates show.
struct Site {
    explicit Site(int region_x = 3, int region_z = -2) : world(std::make_unique<World>(region_x, region_z)), x(world->x0() + 100), z(world->z0() + 200) {
        const BlockId stone = world->id("stone"), grass = world->id("grass_block[snowy=false]");
        for (int iz = 0; iz < region_size; ++iz) {
            for (int ix = 0; ix < region_size; ++ix) {
                world->set(world->x0() + ix, bottom_y, world->z0() + iz, stone);
            }
        }
        for (int iz = -20; iz < 40; ++iz) {
            for (int ix = -20; ix < 40; ++ix) {
                for (int y = bottom_y; y <= kGround; ++y) {
                    world->set(x + ix, y, z + iz, y == kGround ? grass : stone);
                }
            }
        }
    }
    // Counted from the middle of the site; h = 1 stands on the ground.
    void put(int ix, int h, int iz, std::string_view state) { world->set(x + ix, kGround + h, z + iz, world->id(state)); }
    void box(int x0, int h0, int z0, int x1, int h1, int z1, std::string_view state) { world->box(x + x0, kGround + h0, z + z0, x + x1, kGround + h1, z + z1, world->id(state)); }
    void road(int ix, int iz, RoadUse use, int h = 0) { world->notes().road(x + ix, kGround + h, z + iz, use); }

    std::unique_ptr<World> world;
    int x, z;
};

using Check = std::function<void(const Scene&, std::vector<Problem>&)>;

std::set<std::string> found(const Site& site, const Check& check) {
    std::vector<Problem> problems;
    check(Scene(*site.world, book()), problems);
    std::set<std::string> kinds;
    for (const Problem& p : problems) {
        CHECK(site.world->inside(p.x, p.y, p.z));
        kinds.insert(p.check);
    }
    return kinds;
}

void expect(std::string_view what, const Check& check, const std::function<void(Site&)>& plan, const std::set<std::string>& kinds) {
    Site site;
    plan(site);
    const auto got = found(site, check);
    if (got != kinds) {
        std::print(stderr, "{}: found", what);
        for (const std::string& kind : got) {
            std::print(stderr, " [{}]", kind);
        }
        std::println(stderr, "");
    }
    CHECK(got == kinds);
}

void states_are_known() {
    const Check check = [](const Scene& s, auto& out) { check_states(s, book(), out); };
    expect("good states", check, [](Site& s) { s.put(0, 1, 0, "oak_stairs[facing=north,half=top,shape=inner_left]"); }, {});
    expect("bad name", check, [](Site& s) { s.put(0, 1, 0, "oak_stair"); }, {"unknown block"});
    expect("bad property", check, [](Site& s) { s.put(0, 1, 0, "oak_planks[facing=north]"); }, {"unknown block"});
    expect("bad value", check, [](Site& s) { s.put(0, 1, 0, "oak_stairs[facing=up]"); }, {"unknown block"});
    expect("only in the palette", check, [](Site& s) { s.world->id("no_such_block"); }, {"unknown block"});
}

void things_stay_as_built() {
    struct Case {
        std::string_view what;
        std::function<void(Site&)> bad, good;
        std::string kind;
    };
    const std::vector<Case> cases{
        {"plant", [](Site& s) { s.put(0, 0, 0, "stone"); s.put(0, 1, 0, "poppy"); }, [](Site& s) { s.put(0, 1, 0, "poppy"); }, "unsupported plant"},
        {"potted plant", [](Site& s) { s.put(0, 0, 0, "sand"); s.put(0, 1, 0, "oak_sapling[stage=0]"); }, [](Site& s) { s.put(0, 0, 0, "stone"); s.put(0, 1, 0, "potted_oak_sapling"); }, "unsupported plant"},
        {"dead bush", [](Site& s) { s.put(0, 0, 0, "gravel"); s.put(0, 1, 0, "dead_bush"); }, [](Site& s) { s.put(0, 0, 0, "red_sand"); s.put(0, 1, 0, "dead_bush"); }, "unsupported plant"},
        {"crop", [](Site& s) { s.put(0, 1, 0, "wheat[age=7]"); }, [](Site& s) { s.put(0, 0, 0, "farmland[moisture=7]"); s.put(0, 1, 0, "wheat[age=7]"); s.put(1, 0, 0, "water[level=0]"); }, "unsupported plant"},
        {"cactus", [](Site& s) { s.box(0, 0, 0, 1, 0, 0, "sand"); s.put(0, 1, 0, "cactus[age=0]"); s.put(1, 1, 0, "stone"); }, [](Site& s) { s.put(0, 0, 0, "sand"); s.put(0, 1, 0, "cactus[age=0]"); }, "unsupported plant"},
        {"sugar cane", [](Site& s) { s.put(0, 1, 0, "sugar_cane[age=0]"); }, [](Site& s) { s.put(0, 1, 0, "sugar_cane[age=0]"); s.put(1, 0, 0, "water[level=0]"); }, "unsupported plant"},
        {"mushroom in the sun", [](Site& s) { s.put(0, 1, 0, "red_mushroom"); }, [](Site& s) { s.put(0, 1, 0, "red_mushroom"); s.put(0, 5, 0, "stone"); }, "unsupported plant"},
        {"tall plant", [](Site& s) { s.put(0, 1, 0, "lilac[half=lower]"); }, [](Site& s) { s.put(0, 1, 0, "lilac[half=lower]"); s.put(0, 2, 0, "lilac[half=upper]"); }, "half a block missing"},
        {"door", [](Site& s) { s.put(0, 1, 0, "oak_door[facing=north,half=lower,hinge=left]"); s.put(0, 2, 0, "oak_door[facing=south,half=upper,hinge=left]"); },
         [](Site& s) { s.put(0, 1, 0, "oak_door[facing=north,half=lower,hinge=left]"); s.put(0, 2, 0, "oak_door[facing=north,half=upper,hinge=left]"); }, "half a block missing"},
        {"bed", [](Site& s) { s.put(0, 1, 0, "red_bed[facing=east,part=foot]"); s.put(1, 1, 0, "red_bed[facing=west,part=head]"); },
         [](Site& s) { s.put(0, 1, 0, "red_bed[facing=east,part=foot]"); s.put(1, 1, 0, "red_bed[facing=east,part=head]"); }, "half a block missing"},
        {"torch on a slab", [](Site& s) { s.put(0, 1, 0, "oak_slab[type=bottom]"); s.put(0, 2, 0, "torch"); }, [](Site& s) { s.put(0, 1, 0, "oak_fence"); s.put(0, 2, 0, "torch"); }, "nothing to stand on"},
        {"hanging lantern", [](Site& s) { s.put(0, 5, 0, "oak_slab[type=top]"); s.put(0, 4, 0, "lantern[hanging=true]"); }, [](Site& s) { s.put(0, 5, 0, "oak_slab[type=bottom]"); s.put(0, 4, 0, "lantern[hanging=true]"); }, "nothing to hang from"},
        {"wall torch", [](Site& s) { s.put(0, 1, 0, "stone"); s.put(0, 1, 1, "wall_torch[facing=north]"); }, [](Site& s) { s.put(0, 1, 0, "stone"); s.put(0, 1, 1, "wall_torch[facing=south]"); }, "not fixed to anything"},
        {"ladder on stairs", [](Site& s) { s.put(0, 1, 0, "oak_stairs[facing=north,half=bottom]"); s.put(0, 1, 1, "ladder[facing=south]"); },
         [](Site& s) { s.put(0, 1, 0, "oak_stairs[facing=south,half=bottom]"); s.put(0, 1, 1, "ladder[facing=south]"); }, "not fixed to anything"},
        {"vine", [](Site& s) { s.put(0, 3, 0, "vine[north=true]"); }, [](Site& s) { s.box(0, 3, -1, 0, 4, -1, "stone"); s.put(0, 4, 0, "vine[north=true]"); s.put(0, 3, 0, "vine[north=true]"); s.put(0, 2, 0, "vine[north=true]"); }, "not fixed to anything"},
        {"button", [](Site& s) { s.put(0, 1, 0, "oak_fence"); s.put(1, 1, 0, "stone_button[face=wall,facing=east]"); }, [](Site& s) { s.put(0, 1, 0, "stone"); s.put(1, 1, 0, "stone_button[face=wall,facing=east]"); }, "not fixed to anything"},
        {"leaves", [](Site& s) { s.put(0, 5, 0, "oak_leaves[distance=7]"); }, [](Site& s) { s.put(0, 5, 0, "oak_leaves[distance=7,persistent=true]"); s.put(3, 5, 0, "oak_leaves[distance=3]"); }, "leaves will decay"},
        {"sand", [](Site& s) { s.put(0, 2, 0, "sand"); }, [](Site& s) { s.put(0, 1, 0, "oak_slab[type=bottom]"); s.put(0, 2, 0, "sand"); }, "block will fall"},
        {"gravel over water", [](Site& s) { s.put(0, 0, 0, "water[level=0]"); s.put(0, 1, 0, "gravel"); }, [](Site& s) { s.put(0, 1, 0, "gravel"); }, "block will fall"},
        {"powder", [](Site& s) { s.put(0, 0, 0, "red_concrete_powder"); s.put(1, 0, 0, "water[level=0]"); }, [](Site& s) { s.put(0, 0, 0, "red_concrete_powder"); }, "powder will set"},
        {"copper", [](Site& s) { s.put(0, 1, 0, "weathered_cut_copper"); }, [](Site& s) { s.put(0, 1, 0, "waxed_weathered_cut_copper"); s.put(1, 1, 0, "oxidized_copper"); s.put(2, 1, 0, "copper_ore"); }, "copper will weather"},
        {"lightning rod", [](Site& s) { s.put(0, 1, 0, "lightning_rod[facing=up]"); }, [](Site& s) { s.put(0, 1, 0, "waxed_lightning_rod[facing=up]"); }, "copper will weather"},
        {"coral", [](Site& s) { s.put(0, 0, 0, "tube_coral_block"); }, [](Site& s) { s.put(0, 0, 0, "tube_coral_block"); s.put(1, 0, 0, "water[level=0]"); s.put(5, 0, 0, "dead_tube_coral_block"); }, "coral will die"},
        {"dry field", [](Site& s) { s.put(0, 0, 0, "farmland[moisture=7]"); s.put(5, 0, 0, "water[level=0]"); }, [](Site& s) { s.put(0, 0, 0, "farmland[moisture=7]"); s.put(4, 0, 4, "water[level=0]"); }, "farmland will dry out"},
        {"path under a block", [](Site& s) { s.put(0, 0, 0, "dirt_path"); s.put(0, 1, 0, "stone"); }, [](Site& s) { s.put(0, 0, 0, "dirt_path"); }, "soil will change"},
        {"covered grass", [](Site& s) { s.put(0, 1, 0, "stone"); }, [](Site& s) { s.put(0, 1, 0, "glass"); s.put(3, 1, 0, "composter"); }, "soil will change"},
        {"bare dirt", [](Site& s) { s.put(0, 0, 0, "dirt"); }, [](Site& s) { s.put(0, 0, 0, "coarse_dirt"); }, "soil will change"},
        {"lamp", [](Site& s) { s.put(0, 1, 0, "redstone_lamp[lit=true]"); s.put(0, 0, 0, "stone"); }, [](Site& s) { s.put(0, 1, 0, "redstone_lamp[lit=true]"); s.put(0, 0, 0, "redstone_block"); }, "lamp will go out"},
        {"fire", [](Site& s) { s.put(0, 0, 0, "stone"); s.put(0, 1, 0, "fire"); }, [](Site& s) { s.put(0, 0, 0, "netherrack"); s.put(0, 1, 0, "fire"); }, "fire will burn out or spread"},
        {"sapling", [](Site& s) { s.put(0, 1, 0, "oak_sapling[stage=0]"); }, [](Site& s) { s.put(0, 1, 0, "potted_oak_sapling"); s.put(0, 0, 0, "stone"); }, "sapling will grow"},
        {"detector", [](Site& s) { s.put(0, 0, 0, "stone"); s.put(0, 1, 0, "daylight_detector"); }, [](Site&) {}, "reacts to daylight"},
    };
    for (const Case& c : cases) {
        const Check only = [&](const Scene& s, std::vector<Problem>& out) {
            check_still(s, out);
            // Some cases cover grass on purpose; that is another case's fault.
            std::erase_if(out, [&](const Problem& p) { return p.check != c.kind && p.check == "soil will change"; });
            std::erase_if(out, [&](const Problem& p) { return p.check != c.kind && c.kind == "unsupported plant" && p.check == "sapling will grow"; });
        };
        expect(c.what, only, c.bad, {c.kind});
        const Check clean = [&](const Scene& s, std::vector<Problem>& out) {
            check_still(s, out);
            std::erase_if(out, [&](const Problem& p) { return p.check != c.kind && p.check == "soil will change"; });
        };
        expect(std::string(c.what) + ", built well", clean, c.good, {});
    }
}

void fluids_are_held() {
    expect("pond", check_fluids, [](Site& s) { s.box(0, -1, 0, 3, 0, 3, "water[level=0]"); }, {});
    expect("open side", check_fluids, [](Site& s) { s.put(0, 1, 0, "water[level=0]"); }, {"fluid will run out"});
    expect("washes flowers away", check_fluids, [](Site& s) { s.box(-1, 1, -1, 1, 1, 1, "stone"); s.put(0, 1, 0, "water[level=0]"); s.put(1, 1, 0, "poppy"); }, {"fluid will run out"});
    expect("held by a fence", check_fluids, [](Site& s) { s.box(-1, 1, -1, 1, 1, 1, "oak_fence"); s.put(0, 1, 0, "water[level=0]"); }, {});
    expect("hole below", check_fluids, [](Site& s) { s.put(0, -1, 0, "air"); s.put(0, 0, 0, "lava[level=0]"); }, {"fluid will run out"});
    expect("waterfall into a pond", check_fluids, [](Site& s) { s.put(0, 0, 0, "water[level=0]"); s.box(0, 1, 0, 0, 4, 0, "water[level=8]"); }, {});
    expect("waterfall on stone", check_fluids, [](Site& s) { s.box(0, 1, 0, 0, 4, 0, "water[level=8]"); }, {"fluid will run out"});
    expect("waterlogged fence", check_fluids, [](Site& s) { s.put(0, 1, 0, "oak_fence[waterlogged=true]"); }, {"fluid will run out"});
    expect("lava and water", check_fluids, [](Site& s) { s.put(0, 0, 0, "water[level=0]"); s.put(1, 0, 0, "lava[level=0]"); }, {"water meets lava"});
}

void nothing_reaches_the_top() {
    expect("tower", check_top, [](Site& s) { s.put(0, top_y - 2 - kGround, 0, "stone"); }, {});
    expect("cut-off tower", check_top, [](Site& s) { s.put(0, top_y - 1 - kGround, 0, "stone"); }, {"too high"});
}

void roads_can_be_driven() {
    const auto lay = [](Site& s, int from, int to) {
        for (int x = from; x <= to; ++x) {
            for (int z = 0; z < 5; ++z) {
                s.put(x, 0, z, "gray_concrete");
                s.road(x, z, RoadUse::paved);
            }
        }
    };
    expect("good road", check_roads, [&](Site& s) { lay(s, -10, 30); s.put(3, 5, 2, "oak_leaves[persistent=true]"); s.put(4, 1, 2, "polished_deepslate_slab[type=bottom]"); s.put(4, 1, 0, "white_carpet"); }, {});
    expect("low branch", check_roads, [&](Site& s) { lay(s, -10, 30); s.put(3, 4, 2, "oak_leaves[persistent=true]"); }, {"road blocked"});
    expect("hole", check_roads, [&](Site& s) { lay(s, -10, 30); s.put(3, 0, 2, "air"); }, {"hole in a road"});
    expect("step", check_roads, [&](Site& s) {
        lay(s, -10, 5);
        for (int x = 6; x < 12; ++x) {
            s.box(x, 1, 0, x, 2, 4, "gray_concrete");
            for (int z = 0; z < 5; ++z) {
                s.road(x, z, RoadUse::paved, 2);
            }
        }
    }, {"step in a road"});
    expect("cut off", check_roads, [&](Site& s) { lay(s, -10, 2); lay(s, 10, 20); }, {"road joins no other"});
}

void light_reaches_people() {
    const auto check = [](const Scene& s, std::vector<Problem>& out) { check_light(s, layout_of(s.w, std::nullopt), out); };
    const auto street = [](Site& s, bool lamps) {
        for (int x = -18; x < 38; ++x) {
            s.put(x, 0, 0, "gray_concrete");
            s.road(x, 0, RoadUse::street);
            if (lamps && x % 25 == 0) {
                s.put(x, 5, 1, "sea_lantern");
            }
        }
    };
    expect("lit street", check, [&](Site& s) { street(s, true); }, {});
    expect("dark street", check, [&](Site& s) { street(s, false); }, {"street without light"});
    const auto room = [](Site& s, std::string_view lamp) {
        s.box(0, 0, 0, 9, 5, 9, "oak_planks");
        s.box(1, 1, 1, 8, 4, 8, "air");
        s.put(4, 4, 4, lamp);
        s.world->notes().building(s.x, s.z, s.x + 9, s.z + 9, kGround, "house");
    };
    expect("lit room", check, [&](Site& s) { room(s, "lantern[hanging=true]"); }, {});
    expect("dark room", check, [&](Site& s) { room(s, "iron_chain[axis=y]"); }, {"dark room"});
    expect("light behind a wall", check, [&](Site& s) { room(s, "air"); s.put(-1, 2, 4, "sea_lantern"); }, {"dark room"});
    expect("ice by a lamp", check, [](Site& s) { s.put(0, 0, 0, "ice"); s.put(1, 1, 0, "sea_lantern"); }, {"ice will melt"});
    expect("ice further off", check, [](Site& s) { s.put(0, 0, 0, "ice"); s.put(7, 1, 0, "sea_lantern"); s.put(5, 0, 0, "packed_ice"); }, {});
}

void older_checks_work_anywhere() {
    const auto check = [](const Scene& s, std::vector<Problem>& out) { out = find_problems(s.w, layout_of(s.w, Vec3{s.w.x0() + 95, kGround, s.w.z0() + 195})); };
    const auto hut = [](Site& s, bool door) {
        s.box(0, 0, 0, 7, 4, 7, "oak_planks");
        s.box(1, 1, 1, 6, 3, 6, "air");
        if (door) {
            s.box(0, 1, 3, 0, 2, 3, "air");
        }
        s.world->notes().building(s.x, s.z, s.x + 7, s.z + 7, kGround, "hut");
        s.world->notes().place(s.x + 4, kGround + 1, s.z + 4, "bedside");
    };
    expect("hut", check, [&](Site& s) { hut(s, true); }, {});
    expect("walled up", check, [&](Site& s) { hut(s, false); }, {"room out of reach", "place out of reach"});
    expect("two in one place", check, [&](Site& s) { hut(s, true); s.world->notes().building(s.x + 7, s.z, s.x + 12, s.z + 5, kGround, "hut"); }, {"overlap"});
    expect("in the air", check, [](Site& s) { s.put(0, 9, 0, "stone"); }, {"floating"});
    expect("on a pond", check, [](Site& s) { s.box(0, -1, 0, 4, 0, 4, "water[level=0]"); s.put(1, 0, 1, "ice"); s.put(3, 1, 3, "lily_pad"); }, {});
    expect("ice in the air", check, [](Site& s) { s.box(0, -1, 0, 4, 0, 4, "water[level=0]"); s.put(1, 5, 1, "ice"); }, {"floating"});
    expect("a wall on water", check, [](Site& s) { s.box(0, -1, 0, 4, 0, 4, "water[level=0]"); s.put(1, 1, 1, "stone"); s.put(1, 2, 1, "ice"); }, {"floating"});
    expect("bare wall", check, [&](Site& s) { hut(s, true); s.box(0, 1, 7, 7, 9, 7, "stone"); }, {"flat wall"});
    expect("unconnected", check, [](Site& s) { s.put(0, 1, 0, "oak_fence"); }, {"not connected"});
}

// Two regions side by side, the second to the east of the first.
std::set<std::string> joined(const std::function<void(World&, World&)>& plan) {
    auto west = std::make_unique<World>(-1, 0), east = std::make_unique<World>(0, 0);
    for (World* w : {west.get(), east.get()}) {
        w->box(w->x0(), bottom_y, w->z0(), w->x0() + region_size - 1, kGround, w->z0() + region_size - 1, w->id("stone"));
    }
    plan(*west, *east);
    Borders borders;
    std::vector<Problem> problems;
    for (const World* w : {west.get(), east.get()}) {
        std::vector<EdgePiece> pieces;
        find_problems(*w, layout_of(*w, std::nullopt), &pieces);
        borders.emplace(std::pair{w->x0() / region_size, 0}, border_of(Scene(*w, book()), std::move(pieces)));
    }
    check_border(borders.at({-1, 0}), borders.at({0, 0}), Dir::east, problems);
    for (const auto& [region, loose] : loose_edge_pieces(borders)) {
        problems.append_range(loose);
    }
    std::set<std::string> kinds;
    for (const Problem& p : problems) {
        kinds.insert(p.check);
    }
    return kinds;
}

void neighbours_join() {
    using Kinds = std::set<std::string>;
    const auto road = [](World& w, int x, int y) {
        for (int z = 100; z < 110; ++z) {
            w.set(x, y, z, w.id("gray_concrete"));
            w.notes().road(x, y, z, RoadUse::paved);
        }
    };
    const auto pond = [](World& w, int x0, int x1, int y) { w.box(x0, kGround - 5, 50, x1, y, 60, w.id("water[level=0]")); };
    CHECK(joined([](World&, World&) {}) == Kinds{});
    CHECK(joined([](World&, World& east) { east.box(0, kGround + 1, 0, 80, kGround + 6, 511, east.id("stone")); }) == Kinds{"border: land does not join"});
    // A cliff that both sides know about is not a fault.
    CHECK(joined([](World& west, World& east) {
        west.box(-512, kGround + 1, 0, -1, kGround + 9, 200, west.id("stone"));
        east.box(0, kGround + 1, 0, 80, kGround + 9, 201, east.id("stone"));
    }) == Kinds{});
    CHECK(joined([](World&, World& east) { east.box(0, kGround, 0, 80, kGround, 300, east.id("sand")); }) == Kinds{"border: ground changes in a straight line"});
    CHECK(joined([&](World& west, World& east) { road(west, -1, kGround); road(east, 0, kGround); }) == Kinds{});
    CHECK(joined([&](World& west, World&) { road(west, -1, kGround); }) == Kinds{"border: a region reports no roads"});
    CHECK(joined([&](World& west, World& east) { road(west, -1, kGround); road(east, 30, kGround); }) == Kinds{"border: road breaks off"});
    CHECK(joined([&](World& west, World& east) { road(west, -1, kGround); road(east, 0, kGround + 3); }).contains("border: road breaks off"));
    CHECK(joined([&](World& west, World& east) { pond(west, -20, -1, kGround); pond(east, 0, 20, kGround); }) == Kinds{});
    CHECK(joined([&](World& west, World& east) { pond(west, -20, -1, kGround); pond(east, 0, 20, kGround - 1); }).contains("border: water level differs"));
    CHECK(joined([&](World& west, World& east) { pond(west, -20, -1, kGround); east.box(0, kGround - 2, 50, 3, kGround, 60, air); }).contains("border: fluid will run out"));
    // A beam across the border, held up in one region, in both, and in neither.
    CHECK(joined([](World& west, World& east) { west.box(-9, 90, 5, -1, 90, 5, west.id("stone")); east.box(0, 90, 5, 6, 90, 5, east.id("stone")); east.box(6, kGround, 5, 6, 90, 5, east.id("stone")); }) == Kinds{});
    CHECK(joined([](World& west, World& east) { west.box(-9, 90, 5, -1, 90, 5, west.id("stone")); east.box(0, 90, 5, 6, 90, 5, east.id("stone")); }) == Kinds{"floating"});
}

}  // namespace

int main() {
    states_are_known();
    things_stay_as_built();
    fluids_are_held();
    nothing_reaches_the_top();
    roads_can_be_driven();
    light_reaches_people();
    older_checks_work_anywhere();
    neighbours_join();
}
