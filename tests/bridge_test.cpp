// The C++ side of the connection against a plugin that breaks off, dribbles, says nothing or says nonsense. Whatever
// happens, the program must end with a clear error, and a region must never look finished when it is not.
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <map>
#include <thread>
#include <mutex>
#include <memory>
#include <print>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "app/explore.hpp"
#include "app/journal.hpp"
#include "app/region_build.hpp"
#include "check.hpp"
#include "core/noise.hpp"
#include "fake_plugin.hpp"
#include "net/bridge.hpp"
#include "net/send_grid.hpp"

namespace {

constexpr int kSeed = 1;

// A region that is quick to send, with some of everything: sections of air, plain ones and mixed ones.
std::unique_ptr<World> small_region() {
    auto world = std::make_unique<World>(3, 1);
    const BlockId ground = world->id("grass_block[snowy=false]"), stone = world->id("stone");
    world->box(world->x0(), sea_level, world->z0(), world->x0() + region_size - 1, sea_level + 1, world->z0() + region_size - 1, ground);
    Rng rng(5);
    for (int i = 0; i < 4000; ++i) {
        world->set(world->x0() + rng.pick(0, 60), rng.pick(bottom_y, top_y - 1), world->z0() + rng.pick(0, 60), stone);
    }
    return world;
}

// Any of the errors that main() reports in words.
template <typename Action>
bool fails_cleanly(Action action) {
    return throws<std::runtime_error>(action);
}

void a_grid_arrives_through_a_narrow_pipe() {
    Palette palette;
    const BlockId stone = palette.add("minecraft:stone"), dirt = palette.add("minecraft:dirt");
    Grid grid({2, 2, 2}, {-1, 4, 7});
    Rng rng(9);
    for (int i = 0; i < 3000; ++i) {
        grid.at(rng.pick(0, 31), rng.pick(0, 31), rng.pick(0, 31)) = rng.chance(0.5) ? stone : dirt;
    }
    for (const std::size_t piece : {1, 7, 4096}) {
        FakePlugin plugin({.most_at_once = piece, .max_waiting = 3});
        Bridge bridge(plugin.port());
        send_grid(bridge, palette, grid, EmptySections::clear);
        CHECK(count_differences(bridge, palette, grid) == 0);
    }
}

bool is_whole(Bridge& bridge, const World& world) { return count_differences(bridge, world.palette(), world.grid()) == 0; }

void a_broken_connection_never_leaves_a_region_marked() {
    const Atlas atlas(kSeed);
    const auto world = small_region();
    std::size_t all = 0;
    {
        FakePlugin plugin;
        Bridge bridge(plugin.port());
        CHECK(!is_up_to_date(bridge, *world));
        build_region(bridge, *world, arrival_in(*world, atlas));
        CHECK(is_up_to_date(bridge, *world) && is_finished(bridge, *world));
        CHECK(plugin.has_arrival());
        all = plugin.answered();
    }
    // Everywhere near the start and the end, where the marks are written, and here and there between.
    std::vector<std::size_t> breaks;
    for (std::size_t i = 0; i < 8; ++i) {
        breaks.push_back(i);
        breaks.push_back(all - 1 - i);
    }
    for (std::size_t i = 1; i < 4; ++i) {
        breaks.push_back(all * i / 4);
    }
    for (const std::size_t at : breaks) {
        // The world outlives the connection; `later` answers only what the first client got through.
        FakePlugin plugin({.break_off_after = at});
        bool built = false;
        const bool failed = fails_cleanly([&] {
            Bridge bridge(plugin.port());
            build_region(bridge, *world, arrival_in(*world, atlas));
            built = true;
        });
        CHECK(failed != built);
        plugin.behave();
        Bridge bridge(plugin.port());
        if (is_up_to_date(bridge, *world) || is_finished(bridge, *world)) {
            CHECK(plugin.has_arrival());  // it is never built again, so this was the only chance
            CHECK(is_whole(bridge, *world));
        }
    }
}

void a_chunk_that_was_never_saved_is_missed() {
    const Atlas atlas(kSeed);
    const auto world = small_region();
    FakePlugin plugin;
    Bridge bridge(plugin.port());
    build_region(bridge, *world, arrival_in(*world, atlas));
    CHECK(is_up_to_date(bridge, *world) && is_finished(bridge, *world));
    plugin.forget_chunk(world->x0() / 16 + 9, world->z0() / 16 + 20);
    CHECK(!is_up_to_date(bridge, *world) && !is_finished(bridge, *world));
    build_region(bridge, *world, arrival_in(*world, atlas));
    CHECK(is_up_to_date(bridge, *world) && is_whole(bridge, *world));
}

// Such as every region from before chunks had marks of their own. The owner may have built in it since.
void keeping_leaves_a_region_with_only_the_old_mark_alone() {
    FakePlugin plugin;
    constexpr int kRegion = 1, kMarkY = bottom_y - 1, kCorner = kRegion * region_size + region_size - 16;
    {
        // As the earlier version wrote it: bits of bedrock under the last chunk only, here for some other world.
        std::vector<BlockId> cells(section_cells, untouched);
        for (int bit = 0; bit < 64; ++bit) {
            cells[static_cast<std::size_t>((kMarkY & 15) << 8 | bit / 8 << 4 | bit % 8)] = bit % 3 == 0 ? 1 : air;
        }
        Bridge bridge(plugin.port());
        bridge.define_palette(std::vector<std::string>{"minecraft:air", "minecraft:bedrock", "minecraft:gold_block"});
        bridge.set_section({kCorner >> 4, kMarkY >> 4, kCorner >> 4}, ConstSection(cells));
        std::ranges::fill(cells, BlockId{2});
        bridge.set_section({kRegion * region_size / 16 + 5, 5, kRegion * region_size / 16 + 5}, ConstSection(cells));
        bridge.finish();
    }
    const std::size_t before = plugin.sections_written();
    CHECK(::setenv("MC_BRIDGE_PORT", std::to_string(plugin.port()).c_str(), 1) == 0);
    explore(invented_source(kSeed), {.player = "", .around = std::pair{kRegion, kRegion}, .reach = 0, .keep = true});
    CHECK(plugin.sections_written() == before);
    CHECK(plugin.block(kRegion * region_size + 5 * 16, 5 * 16, kRegion * region_size + 5 * 16) == "minecraft:gold_block");
    CHECK(!plugin.has_arrival());
    // The other way round, so that this test cannot pass by never building anything.
    explore(invented_source(kSeed), {.player = "", .around = std::pair{kRegion, kRegion}, .reach = 0, .keep = false});
    CHECK(plugin.sections_written() > before && plugin.has_arrival());
}

void looking_at_regions_does_not_keep_them_loaded() {
    FakePlugin plugin;
    Bridge bridge(plugin.port());
    const auto world = small_region();
    is_up_to_date(bridge, *world);
    CHECK(plugin.held() == 0);
    is_finished(bridge, *world);
    CHECK(plugin.held() == 0);
}

void nonsense_is_an_error() {
    const auto try_with = [](Misbehaviour how) {
        FakePlugin plugin(std::move(how));
        return fails_cleanly([&] {
            Bridge bridge(plugin.port(), std::chrono::milliseconds(200));
            bridge.fill({0, 0, 0}, {1, 1, 1}, air);
            static_cast<void>(bridge.get_section({0, 0, 0}));
        });
    };
    CHECK(try_with({.silent = true}));
    CHECK(try_with({.max_waiting = 0}));  // nothing could ever be sent
    CHECK(try_with({.says_instead = wire::Bytes{0, 0, 0, 0}}));
    CHECK(try_with({.says_instead = wire::Bytes{0xff, 0xff, 0xff, 0xff}}));
    CHECK(try_with({.says_instead = wire::Bytes{0, 0, 0, 5, 0x80, 0, 0, 0, 1}}));        // an empty greeting
    CHECK(try_with({.says_instead = wire::Bytes{0, 0, 0, 9, 0x80, 0, 0, 0, 1, 0, 99, 0, 64}}));  // another version
    CHECK(try_with({.says_instead = wire::Bytes{0, 0, 0, 5, 0x81, 0, 0, 0, 1}}));        // an error without a code
    CHECK(try_with({.says_instead = wire::Bytes{'H', 'T', 'T', 'P', '/', '1', '.', '1', ' '}}));
    Rng rng(77);
    for (int i = 0; i < 40; ++i) {
        wire::Bytes noise(static_cast<std::size_t>(rng.pick(9, 300)));
        for (std::uint8_t& byte : noise) {
            byte = static_cast<std::uint8_t>(rng.bits());
        }
        noise[0] = noise[1] = noise[2] = 0;  // so that it gets past the length sometimes
        CHECK(try_with({.says_instead = noise}));
    }
}

void a_second_client_is_told_why_it_waits() {
    FakePlugin plugin;
    Bridge first(plugin.port());
    try {
        Bridge second(plugin.port(), std::chrono::milliseconds(200));
        CHECK(false);
    } catch (const ConnectionError& error) {
        CHECK(std::string_view(error.what()).contains("another client"));
    }
    first.finish();
}

// Regions of the real world have heights of their own, and some have no map yet.
void explore_builds_what_the_source_has() {
    FakePlugin plugin;
    CHECK(::setenv("MC_BRIDGE_PORT", std::to_string(plugin.port()).c_str(), 1) == 0);
    constexpr int kBottom = 1488, kTop = 1744;
    int made = 0;
    const Source source{
        .missing = [](Source::Region r) { return r.first == 8 ? std::string("its tile") : std::string(); },
        .make = [&](Source::Region r) {
            CHECK(r.first != 8);
            ++made;
            auto world = std::make_unique<World>(r.first, r.second, kBottom, kTop);
            const BlockId stone = world->id("stone");
            world->set(world->x0(), kBottom, world->z0(), stone);
            world->set(world->x0(), kTop - 1, world->z0(), stone);
            return world;
        },
        .kind = [](Source::Region) { return std::string("a mountain"); },
        .arrival = [](const World&) { return std::optional<Arrival>(); },
        .all = {},
        .version = [](Source::Region) { return std::string("one"); },
    };
    explore(source, {.player = "", .around = std::pair{9, 2}, .reach = 1, .keep = false});
    CHECK(made == 6);  // three of the nine have no tile
    CHECK(plugin.block(9 * region_size, kBottom, 2 * region_size) == "minecraft:stone");
    CHECK(plugin.block(9 * region_size, kTop - 1, 2 * region_size) == "minecraft:stone");
    CHECK(!plugin.has_arrival());
    // Known again by its marks, which lie under its own lowest section.
    const std::size_t before = plugin.sections_written();
    explore(source, {.player = "", .around = std::pair{9, 2}, .reach = 0, .keep = false});
    CHECK(plugin.sections_written() == before);
}

// A folder that goes away with the test.
struct Folder {
    static inline int next = 0;
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("mc-world-test-" + std::to_string(::getpid()) + "-" + std::to_string(next++));
    Folder() {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~Folder() { std::filesystem::remove_all(path); }
};

void the_journal_survives_a_power_cut() {
    const Folder folder;
    const Journal::Entry old{"tile-1", 7, 11, -48, 208, 1'000}, late{"tile-2", 7, 12, 1488, 1744, 9'000};
    {
        Journal journal(folder.path);
        journal.add({-3, 4}, old);
        journal.add({5, -6}, late);
        CHECK(!journal.is_recent({5, -6}));  // seen being built in this very run
    }
    const auto file = folder.path / "mc-world-built.txt";
    const auto whole = std::filesystem::file_size(file);
    for (std::uintmax_t cut = 0; cut <= whole; ++cut) {
        Folder half;
        std::filesystem::copy_file(file, half.path / "mc-world-built.txt");
        std::filesystem::resize_file(half.path / "mc-world-built.txt", whole - cut);
        Journal journal(half.path);
        for (const auto& [region, entry] : {std::pair{Journal::Region{-3, 4}, old}, {Journal::Region{5, -6}, late}}) {
            const auto found = journal.find(region);  // right or not at all
            CHECK(!found || (found->source == entry.source && found->fingerprint == entry.fingerprint && found->bottom == entry.bottom && found->top == entry.top && found->when == entry.when));
        }
        journal.add({8, 8}, late);
        CHECK(Journal(half.path).find({8, 8}).has_value());
    }
    const Journal again(folder.path);
    CHECK(again.size() == 2 && !again.is_recent({-3, 4}) && again.is_recent({5, -6}));
    CHECK(throws<std::runtime_error>([&] { Journal("/proc").add({1, 1}, old); }));
}

void building_outwards_goes_ring_by_ring_and_resumes() {
    FakePlugin plugin;
    CHECK(::setenv("MC_BRIDGE_PORT", std::to_string(plugin.port()).c_str(), 1) == 0);
    const Folder folder;
    std::vector<Source::Region> made;
    std::set<Source::Region> tiles;
    std::map<Source::Region, int> versions;
    int height = 256;
    for (int x = -2; x <= 2; ++x) {
        for (int z = -2; z <= 2; ++z) {
            tiles.insert({x, z});
        }
    }
    tiles.erase({1, 1});  // not made yet
    const Source source{
        .missing = [&](Source::Region r) { return tiles.contains(r) ? std::string() : std::string("its tile"); },
        .make = [&](Source::Region r) {
            made.push_back(r);
            if (r == Source::Region{0, 2}) {
                throw std::runtime_error("a damaged tile");
            }
            auto world = std::make_unique<World>(r.first, r.second, 0, height);
            world->set(world->x0(), height - 1, world->z0(), world->id("stone"));
            world->set(world->x0(), versions[r], world->z0(), world->id("dirt"));
            return world;
        },
        .kind = [](Source::Region) { return std::string("a place"); },
        .arrival = [](const World&) { return std::optional<Arrival>(); },
        .all = [&] { return std::vector<Source::Region>(tiles.begin(), tiles.end()); },
        .version = [&](Source::Region r) { return "v" + std::to_string(versions[r]); },
        .home_x = 256,
        .home_z = 256,
    };
    ExploreOptions options{.player = "Nobody", .around = {}, .reach = 0, .keep = false, .outwards = true, .folder = folder.path, .most_gigabytes = 100, .least_free = 0, .then_stop = true, .most = 7};
    explore(source, options);
    CHECK(made.size() == 7 && made.front() == (Source::Region{0, 0}));
    const auto rings = [&] { return std::ranges::is_sorted(made, {}, [](Source::Region r) { return r.first * r.first + r.second * r.second; }); };
    CHECK(rings());
    // Stopped there, it goes on there: what was built is not even made again.
    options.most = 0;
    explore(source, options);
    CHECK(made.size() == 24 && rings());
    CHECK(plugin.block(2 * region_size, 255, 2 * region_size) == "minecraft:stone");
    made.clear();
    explore(source, options);
    CHECK(made == (std::vector<Source::Region>{{0, 2}}));  // the damaged one is tried again
    // A tile arrives and another changes, to a lower region: the old top must not stay in the air.
    tiles.insert({1, 1});
    versions[{-1, 0}] = 3;
    height = 128;
    made.clear();
    explore(source, options);
    // All were built within minutes, so all are looked at again, the nearest first; what the marks prove is not made again.
    CHECK(made == (std::vector<Source::Region>{{-1, 0}, {1, 1}, {0, 2}}));
    CHECK(plugin.block(-region_size, 255, 0) == "minecraft:air" && plugin.block(-region_size, 127, 0) == "minecraft:stone");

    // Both limits stop it before anything is made.
    tiles.insert({3, 0});
    made.clear();
    options.least_free = 1e9;
    explore(source, options);
    CHECK(made.empty());
    options.least_free = 0;
    options.most_gigabytes = 0;
    explore(source, options);
    CHECK(made.empty());
}

void the_next_region_is_worked_out_while_one_is_placed() {
    FakePlugin plugin;
    CHECK(::setenv("MC_BRIDGE_PORT", std::to_string(plugin.port()).c_str(), 1) == 0);
    const Folder folder;
    std::mutex guard;  // make runs beside everything else
    std::map<Source::Region, int> made, versions;
    std::set<std::thread::id> threads;
    const Source source{
        .missing = [](Source::Region) { return std::string(); },
        .make = [&](Source::Region r) {
            const std::scoped_lock lock(guard);
            threads.insert(std::this_thread::get_id());
            auto world = std::make_unique<World>(r.first, r.second, 0, 64);
            world->set(world->x0(), versions[r], world->z0(), world->id("stone"));
            ++made[r];
            if (r == Source::Region{1, 0} && versions[r] == 0) {
                versions[r] = 5;  // its data is replaced just after it was read
            }
            if (r == Source::Region{1, 1}) {
                throw std::runtime_error("a damaged tile");
            }
            return world;
        },
        .kind = [](Source::Region) { return std::string("a place"); },
        .arrival = [](const World&) { return std::optional<Arrival>(); },
        .all = [] {
            std::vector<Source::Region> all;
            for (int i = 0; i < 25; ++i) {
                all.emplace_back(i % 5 - 2, i / 5 - 2);
            }
            return all;
        },
        .version = [&](Source::Region r) {
            const std::scoped_lock lock(guard);
            return "v" + std::to_string(versions[r]);
        },
        .home_x = 256,
        .home_z = 256,
        .beside = true,
    };
    const ExploreOptions options{.player = "Nobody", .around = {}, .reach = 1, .keep = false, .outwards = true, .folder = folder.path, .most_gigabytes = 100, .least_free = 0, .then_stop = true, .most = 0};
    explore(source, options);
    CHECK(threads.size() > 1);
    CHECK(made.size() == 25);
    for (const auto& [region, times] : made) {
        const bool replaced = region == Source::Region{1, 0};
        if (times != (replaced ? 2 : 1)) {
            std::println("region {},{} was made {} times", region.first, region.second, times);
        }
        CHECK(times == (replaced ? 2 : 1));
        if (region != Source::Region{1, 1}) {
            const int x = region.first * region_size, z = region.second * region_size;
            CHECK(plugin.block(x, replaced ? 5 : 0, z) == "minecraft:stone");
            CHECK(!replaced || plugin.block(x, 0, z) == "minecraft:air");
        }
    }
}

void what_lies_ahead_of_a_traveller_is_built() {
    for (const double speed : {0.0, 28.0}) {  // 28 blocks a second are 100 km/h
        FakePlugin plugin({.player_speed = speed});
        CHECK(::setenv("MC_BRIDGE_PORT", std::to_string(plugin.port()).c_str(), 1) == 0);
        const Folder folder;
        std::set<Source::Region> made;
        const Source source{
            .missing = [](Source::Region) { return std::string(); },
            .make = [&](Source::Region r) {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                made.insert(r);
                auto world = std::make_unique<World>(r.first, r.second, 0, 16);
                world->set(world->x0(), 0, world->z0(), world->id("stone"));
                return world;
            },
            .kind = [](Source::Region) { return std::string("a place"); },
            .arrival = [](const World&) { return std::optional<Arrival>(); },
            .all = {},
            .version = [](Source::Region) { return std::string("v"); },
            .home_x = 0,
            .home_z = 0,
        };
        explore(source, {.player = "Somebody", .around = {}, .reach = 1, .keep = false, .outwards = false, .folder = folder.path, .most_gigabytes = 100, .least_free = 0, .then_stop = true, .most = 0});
        for (int z = -1; z <= 1; ++z) {
            CHECK(made.contains({1, z}) && made.contains({-1, z}));
            CHECK(made.contains({2, z}) == (speed > 0));
        }
    }
}

void a_region_is_out_of_date_when_its_files_change_and_only_then() {
    const Folder folder;
    const auto write = [&](const char* name, const char* text) { std::ofstream(folder.path / name) << text; };
    const Source source = victoria_source(folder.path);
    write("4_-7.bin", "a tile");
    write("readme.bin", "not a tile");
    CHECK(source.all() == (std::vector<Source::Region>{{4, -7}}));
    const std::string bare = source.version({4, -7});
    std::filesystem::last_write_time(folder.path / "4_-7.bin", std::filesystem::file_time_type::clock::now() + std::chrono::hours(1));
    CHECK(source.version({4, -7}) == bare);
    write("4_-7.lines", "");
    const std::string empty = source.version({4, -7});
    write("4_-7.lines", "a fence");
    const std::string fenced = source.version({4, -7});
    CHECK(empty != bare && fenced != bare && fenced != empty);
    CHECK(source.all().size() == 1);
    std::filesystem::remove(folder.path / "4_-7.lines");
    CHECK(source.version({4, -7}) == bare);
    write("4_-7.bin", "another tile");
    CHECK(source.version({4, -7}) != bare);
    CHECK(bare.find(' ') == bare.npos);  // one word, as the journal needs it
}

void words_are_sent_and_a_new_text_is_a_new_version() {
    FakePlugin plugin;
    Bridge bridge(plugin.port());
    const auto with_text = [](const char* text) {
        World world(3, 1, 0, 64);
        const int x = world.x0() + 5, z = world.z0() + 5;
        world.set(x, 9, z, world.id("stone"));
        world.set(x, 10, z, world.id("oak_sign[rotation=0,waterlogged=false]"));
        SignText sign;
        sign.front.lines[0] = text;
        world.write_on(x, 10, z, sign);
        return world;
    };
    const World world = with_text("Flinders Street"), renamed = with_text("Swanston Street");
    build_region(bridge, world, std::nullopt);
    CHECK(plugin.extras_written() == 1);
    CHECK(is_up_to_date(bridge, world));
    CHECK(!is_up_to_date(bridge, renamed));
}

// A region with a post, as explore() builds it. Every test below changes one thing and looks at what is sent.
struct Rebuilt {
    static constexpr int kBottom = 0, kPost = 40;  // from the region's corner, so in the chunk 2, 2
    using Chunk = std::pair<int, int>;

    FakePlugin plugin;
    Folder folder;
    std::string version = "one";
    int top = 64;
    std::function<void(World&)> change = [](World&) {};
    bool changes_only = true;

    std::unique_ptr<World> world() const {
        auto made = std::make_unique<World>(3, 1, kBottom, top);
        const BlockId stone = made->id("stone");
        made->box(made->x0(), 0, made->z0(), made->x0() + region_size - 1, 1, made->z0() + region_size - 1, stone);
        made->box(made->x0() + kPost, 2, made->z0() + kPost, made->x0() + kPost, 6, made->z0() + kPost, made->id("oak_fence"));
        made->set(made->x0() + 100, 2, made->z0() + 5, made->id("oak_sign[rotation=0,waterlogged=false]"));
        change(*made);
        return made;
    }
    // What chunks of the region got blocks, not counting the marks below it.
    std::set<Chunk> build() {
        CHECK(::setenv("MC_BRIDGE_PORT", std::to_string(plugin.port()).c_str(), 1) == 0);
        const Source source{
            .missing = [](Source::Region) { return std::string(); },
            .make = [this](Source::Region) { return world(); },
            .kind = [](Source::Region) { return std::string("a place"); },
            .arrival = [](const World&) { return std::optional<Arrival>(); },
            .all = {},
            .version = [this](Source::Region) { return version; },
        };
        plugin.take_writes();
        explore(source, {.player = "", .around = std::pair{3, 1}, .reach = 0, .changes_only = changes_only, .folder = folder.path, .least_free = 0});
        std::set<Chunk> sent;
        for (const auto& [x, y, z] : plugin.take_writes()) {
            if (y >= kBottom / 16) {
                sent.insert({x - 3 * region_size / 16, z - region_size / 16});
            }
        }
        return sent;
    }
    bool is_right() {
        Bridge bridge(plugin.port());
        const auto wanted = world();
        const ReadBack found = read_back(bridge, *wanted);
        return found.blocks == 0 && found.words == 0 && is_up_to_date(bridge, *wanted) && is_finished(bridge, *wanted);
    }
    std::filesystem::path journal() const { return folder.path / "mc-world-built.txt"; }
};
constexpr std::size_t kAllChunks = 1024;

void remove_post(World& world) {
    world.box(world.x0() + Rebuilt::kPost, 2, world.z0() + Rebuilt::kPost, world.x0() + Rebuilt::kPost, 6, world.z0() + Rebuilt::kPost, air);
}

void one_changed_post_sends_one_chunk() {
    Rebuilt region;
    CHECK(region.build().size() == kAllChunks && region.is_right());
    const std::string post = region.plugin.block(3 * region_size + 40, 4, region_size + 40);
    CHECK(post == "minecraft:oak_fence");
    // A player's house in another chunk stays, one in the changed chunk goes.
    const auto dig = [&](int x) {
        Bridge bridge(region.plugin.port());
        bridge.define_palette(std::vector<std::string>{"minecraft:air", "minecraft:gold_block"});
        std::vector<BlockId> cells(section_cells, untouched);
        cells[10 << 8] = 1;
        bridge.set_section({3 * region_size / 16 + x, 0, region_size / 16 + 2}, ConstSection(cells));
        bridge.finish();
    };
    dig(2);
    dig(7);
    region.version = "two";
    region.change = remove_post;
    CHECK(region.build() == (std::set<Rebuilt::Chunk>{{2, 2}}));
    CHECK(region.plugin.block(3 * region_size + 40, 4, region_size + 40) == "minecraft:air");
    CHECK(region.plugin.block(3 * region_size + 2 * 16, 10, region_size + 2 * 16) == "minecraft:air");
    CHECK(region.plugin.block(3 * region_size + 7 * 16, 10, region_size + 2 * 16) == "minecraft:gold_block");
    {
        // The house is no fault of the building, and a hole in a chunk without its mark is.
        Bridge bridge(region.plugin.port());
        const auto wanted = region.world();
        CHECK(is_up_to_date(bridge, *wanted));
        const ReadBack house = read_back(bridge, *wanted);
        CHECK(house.blocks == 1 && house.changed_since == 1 && house.words == 0);
        region.plugin.forget_chunk(3 * region_size / 16 + 9, region_size / 16);
        const ReadBack hole = read_back(bridge, *wanted);
        CHECK(hole.blocks > 1 && hole.changed_since == 1);
    }
    // Without being asked to spare anything, everything is sent, as ever.
    region.version = "three";
    region.change = [](World&) {};
    region.changes_only = false;
    CHECK(region.build().size() == kAllChunks && region.is_right());
}

void what_lies_over_a_chunks_edge_is_sent_on_both_sides_or_on_the_one_that_differs() {
    Rebuilt region;
    const auto arm = [](int from, int to, const char* block) {
        return [=](World& w) { w.box(w.x0() + from, 20, w.z0() + 40, w.x0() + to, 20, w.z0() + 40, w.id(block)); };
    };
    region.change = arm(44, 52, "stone");  // from the chunk 2 into 3
    region.build();
    region.version = "two";
    region.change = arm(44, 50, "stone");  // shorter: only the far end differs
    CHECK(region.build() == (std::set<Rebuilt::Chunk>{{3, 2}}) && region.is_right());
    region.version = "three";
    region.change = arm(44, 50, "dirt");
    CHECK(region.build() == (std::set<Rebuilt::Chunk>{{2, 2}, {3, 2}}) && region.is_right());
    // Only the words of a sign: its chunk goes, and its words with it.
    region.version = "four";
    region.change = [&](World& w) {
        arm(44, 50, "dirt")(w);
        SignText sign;
        sign.front.lines[0] = "Swanston Street";
        w.write_on(w.x0() + 100, 2, w.z0() + 5, sign);
    };
    const std::size_t words = region.plugin.extras_written();
    CHECK(region.build() == (std::set<Rebuilt::Chunk>{{6, 0}}) && region.is_right());
    CHECK(region.plugin.extras_written() == words + 1);
    // The last chunk's mark closes the building. It must also work when that chunk is the one that differs.
    region.version = "five";
    region.change = [](World& w) { w.set(w.x0() + region_size - 1, 9, w.z0() + region_size - 1, w.id("stone")); };
    CHECK(region.build() == (std::set<Rebuilt::Chunk>{{2, 2}, {3, 2}, {6, 0}, {31, 31}}) && region.is_right());
}

void the_order_of_the_palette_changes_nothing() {
    Rebuilt region;
    region.build();
    region.version = "two";
    region.change = [](World& w) {
        // One more kind of block that is used nowhere, and one chunk that uses a new one.
        w.id("gold_block");
        w.set(w.x0() + 300, 9, w.z0() + 300, w.id("dirt"));
    };
    CHECK(region.build() == (std::set<Rebuilt::Chunk>{{18, 18}}) && region.is_right());
}

void whatever_cannot_be_trusted_is_sent_whole() {
    const auto change = [](Rebuilt& region) {
        region.version = "two";
        region.change = remove_post;
    };
    // The journal is gone, cut off, or says something else.
    for (const int damage : {0, 1, 2, 3}) {
        Rebuilt region;
        region.build();
        if (damage == 0) {
            std::filesystem::remove(region.journal());
        } else if (damage == 1) {
            std::filesystem::resize_file(region.journal(), std::filesystem::file_size(region.journal()) - 3);
        } else {
            Journal journal(region.folder.path);
            Journal::Entry entry = *journal.find({3, 1});
            (damage == 2 ? entry.fingerprint : entry.program) ^= 1;
            journal.add({3, 1}, entry);
        }
        change(region);
        // Which program built it does not matter: the marks say what it built.
        CHECK(region.build().size() == (damage == 3 ? 1 : kAllChunks));
        CHECK(region.is_right());
    }
    // One chunk was never saved, or has another mark.
    for (const int chunk : {0, 500, 1023}) {
        Rebuilt region;
        region.build();
        region.plugin.forget_chunk(3 * region_size / 16 + chunk % 32, region_size / 16 + chunk / 32);
        change(region);
        CHECK(region.build().size() == kAllChunks && region.is_right());
    }
    // Other heights: what is left above must go everywhere.
    {
        Rebuilt region;
        region.top = 128;
        region.change = [](World& w) { w.set(w.x0() + 200, 120, w.z0() + 200, w.id("stone")); };
        region.build();
        region.top = 64;
        change(region);
        CHECK(region.build().size() == kAllChunks && region.is_right());
        CHECK(region.plugin.block(3 * region_size + 200, 120, region_size + 200) == "minecraft:air");
    }
}

// Until this version all chunks had one mark, the region's. Where that one is right nothing is sent but the new marks, so
// what players built stays. Everything else goes whole, once; so it does after any later change of what a mark is made of.
void marks_of_another_kind_make_everything_go_once_unless_the_region_is_the_same() {
    constexpr std::uint64_t kSame = 0xdacf54e636adb8bb;  // what release 7 (59d94c7) says of this region
    for (const std::uint64_t old : {kSame, std::uint64_t{0x123456789abcdef}}) {
        for (const int replaced : {0, 700}) {  // some may have been replaced already when that was cut off
            Rebuilt region;
            region.build();
            {
                Bridge bridge(region.plugin.port());
                bridge.define_palette(std::vector<std::string>{"minecraft:air", "minecraft:bedrock", "minecraft:gold_block"});
                std::vector<BlockId> cells(section_cells, untouched);
                for (int bit = 0; bit < 64; ++bit) {
                    cells[static_cast<std::size_t>(15 << 8 | bit / 8 << 4 | bit % 8)] = (old >> bit & 1) != 0 ? 1 : air;
                }
                for (int chunk = replaced; chunk < 1024; ++chunk) {
                    bridge.set_section({3 * region_size / 16 + chunk % 32, Rebuilt::kBottom / 16 - 1, region_size / 16 + chunk / 32}, ConstSection(cells));
                }
                std::ranges::fill(cells, untouched);
                cells[10 << 8] = 2;
                bridge.set_section({3 * region_size / 16 + 7, 0, region_size / 16 + 2}, ConstSection(cells));
                bridge.finish();
                Journal journal(region.folder.path);
                Journal::Entry entry = *journal.find({3, 1});
                entry.fingerprint = old;
                entry.program ^= 1;
                journal.add({3, 1}, entry);
            }
            const auto house = [&] { return region.plugin.block(3 * region_size + 7 * 16, 10, region_size + 2 * 16); };
            CHECK(region.build().size() == (old == kSame ? 0 : kAllChunks));
            CHECK(house() == (old == kSame ? "minecraft:gold_block" : "minecraft:air"));
            {
                Bridge bridge(region.plugin.port());
                CHECK(is_up_to_date(bridge, *region.world()));
            }
            CHECK(region.build().empty());  // once
            region.version = "two";
            region.change = remove_post;
            CHECK(region.build().size() == 1 && house() == (old == kSame ? "minecraft:gold_block" : "minecraft:air"));
        }
    }
}

// The program or the server ends anywhere while a change is sent: next time everything goes, or it was finished.
void a_change_that_was_cut_off_is_made_up_for() {
    const auto atlas_free = std::optional<Arrival>();
    Rebuilt plain;
    const auto before = plain.world();
    plain.change = [](World& w) {
        remove_post(w);
        w.set(w.x0() + 300, 9, w.z0() + 300, w.id("dirt"));
        SignText sign;
        sign.front.lines[0] = "Swanston Street";
        w.write_on(w.x0() + 100, 2, w.z0() + 5, sign);
    };
    const auto after = plain.world();
    const Contents was = contents_of(*before), is = contents_of(*after);
    const Built built{was.fingerprint, before->bottom(), before->top()};
    const auto update = [&](Bridge& bridge) {
        const auto chunks = outdated_chunks(bridge, *after, is, built);
        build_region(bridge, *after, is, atlas_free, Heights{built.bottom, built.top}, chunks);
        return chunks.size();
    };
    std::size_t first = 0, all = 0;
    {
        FakePlugin plugin;
        Bridge bridge(plugin.port());
        build_region(bridge, *before, atlas_free);
        first = plugin.answered();
        CHECK(update(bridge) == 3);
        all = plugin.answered();
        CHECK(is_whole(bridge, *after) && outdated_chunks(bridge, *after, is, built).empty());
    }
    std::size_t half_done = 0;
    for (std::size_t at = first + kAllChunks; at < all; ++at) {
        FakePlugin plugin({.break_off_after = at});
        CHECK(fails_cleanly([&] {
            Bridge bridge(plugin.port());
            build_region(bridge, *before, atlas_free);
            update(bridge);
        }));
        plugin.behave();
        Bridge bridge(plugin.port());
        const bool finished = is_finished(bridge, *after);
        const std::size_t left = outdated_chunks(bridge, *after, is, built).size();
        CHECK(left == 0 || left == 3 || left == kAllChunks);
        if (left == 0) {
            CHECK(is_whole(bridge, *after) && plugin.extras_written() == 2);
        } else {
            CHECK(finished == (left == 3));  // untouched so far, or not to be taken for finished
            half_done += left == kAllChunks ? 1 : 0;
            CHECK(update(bridge) == left && is_whole(bridge, *after) && is_up_to_date(bridge, *after));
        }
    }
    CHECK(half_done > 10);
}

}  // namespace

int main() {
    one_changed_post_sends_one_chunk();
    what_lies_over_a_chunks_edge_is_sent_on_both_sides_or_on_the_one_that_differs();
    the_order_of_the_palette_changes_nothing();
    whatever_cannot_be_trusted_is_sent_whole();
    marks_of_another_kind_make_everything_go_once_unless_the_region_is_the_same();
    a_change_that_was_cut_off_is_made_up_for();
    a_grid_arrives_through_a_narrow_pipe();
    a_second_client_is_told_why_it_waits();
    nonsense_is_an_error();
    looking_at_regions_does_not_keep_them_loaded();
    a_chunk_that_was_never_saved_is_missed();
    keeping_leaves_a_region_with_only_the_old_mark_alone();
    a_broken_connection_never_leaves_a_region_marked();
    explore_builds_what_the_source_has();
    the_journal_survives_a_power_cut();
    building_outwards_goes_ring_by_ring_and_resumes();
    a_region_is_out_of_date_when_its_files_change_and_only_then();
    words_are_sent_and_a_new_text_is_a_new_version();
    the_next_region_is_worked_out_while_one_is_placed();
    what_lies_ahead_of_a_traveller_is_built();
}
