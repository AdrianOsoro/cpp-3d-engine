// How often a frame asks the general heap for memory, and where. When nothing new happens it is never (OBJECTIVES.md, Memory).
// While land comes and goes it is seldom, and the limit is what is true today; whoever makes it better lowers it.
//
// The frame is the game's own (tools/play.cpp) without window and card: loading, land, steps of the player and their hands,
// choosing what to draw, and what lies on top. Errands run between the frames, on this thread but uncounted, so that every run
// is the same. With the word "all" it lists every place, not only the busiest.
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <print>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/profiler.hpp"
#include "engine/change/world_save.hpp"
#include "engine/hands/hands.hpp"
#include "engine/hands/player_state.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/measure/heap_places.hpp"
#include "engine/menu/hud.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/check.hpp"
#include "engine/tools/play/keys.hpp"
#include "engine/view/flight.hpp"
#include "engine/view/land_changes.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/world_loader.hpp"

using namespace engine;

namespace {

constexpr int kWidth = 1920, kHeight = 1080;
constexpr double kFrame = 1.0 / 60;

// Flat stone, with a tower of 8 x 8 m and 24 m high every 64 m.
class Towers : public WorldSource {
public:
    std::optional<Region> load(int x, int z) override {
        Region region;
        region.low = {x * 512, -32, z * 512};
        region.high = {x * 512 + 512, 32, z * 512 + 512};
        region.names = {"nothing", "stone", "brick"};
        Cells ground, tower{};
        ground.fill(1);
        for (int py = 0; py < 24; ++py) {
            for (int pz = 8; pz < 16; ++pz) {
                for (int px = 8; px < 16; ++px) {
                    tower[cell_index(px, py, pz)] = 2;
                }
            }
        }
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            const Int3 at = box.place(i);
            region.sections.push_back(at.y < 0 ? PackedSection::pack(ground) : (at.x & 1) == 0 && (at.z & 1) == 0 ? PackedSection::pack(tower) : PackedSection());
        }
        return region;
    }
    std::string name_of_empty() override { return "nothing"; }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) {
            looks[i].empty = names[i] == "nothing";
        }
        return looks;
    }
    std::vector<Material> materials() override { return std::vector<Material>(1); }
    std::vector<Feel> feels_of(std::span<const std::string> names) override {
        std::vector<Feel> feels;
        for (const std::string& name : names) {
            feels.push_back(name == "nothing" ? Feel::passable : Feel::solid);
        }
        return feels;
    }
};

// Asks for nothing itself, so what is counted is the engine's.
class Blind : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

struct Folder {
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("engine_steady_frame_test_" + std::to_string(getpid()));
    ~Folder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
};

LoadRules rules() {
    LoadRules out;
    out.full_detail = 64;
    out.view = 1000;
    return out;
}

struct Game {
    Folder folder;
    Towers source;
    Blind painter;
    Errands errands{0};
    Jobs jobs{1};
    WorldSave save{folder.path, kRegionEdge};
    WorldLoader loader{source, painter, errands, rules(), &save};
    LoadedLand land;
    LandChanges changes{loader, land, jobs};
    Player player{{0.5, 0, 0.5}};
    Hands hands;
    Deed deed;
    Hud hud{.row = std::vector<RowThing>(kRow, RowThing{.name = "Oak planks"})};
    Messages messages;
    static std::vector<Hint> all_hints() { return tools::usual_hints([](Control) { return std::string("key"); }); }
    Hints hints{all_hints()};
    std::set<std::string> known;
    Flat flat;
    std::vector<DrawItem> items;

    Game() {
        hands.row.fill(loader.names().number("stone"));
        for (const Hint& hint : all_hints()) {
            known.insert(hint.name);
        }
    }

    // In the order of the game's own loop.
    void frame(const Wishes& wishes) {
        const Timed timed("frame");
        loader.update(player.eye().at, player.walker().body.velocity);
        land.update(loader);
        player.frame(land, kFrame, wishes, [&](const Walker& walker, const Wishes& now) {
            {
                Ground ground(land.cells(), land.solids());
                step_hands(ground, land.hands(), hands, walker, {}, now, {}, static_cast<float>(kFrame), deed);
            }
            if (!deed.empty()) {
                changes.change(deed);
            }
            changes.end_step();
        });
        save.update(kFrame, errands);
        const Eye eye = player.eye();
        const Camera camera = Gaze{static_cast<double>(eye.yaw), static_cast<double>(eye.pitch)}.camera(eye.at, 80, kWidth, kHeight);
        loader.choose(camera, items);
        for (const std::string& problem : save.take_problems()) {
            messages.say(problem);
        }
        messages.step(kFrame);
        flat.clear();
        hud.draw(flat, kWidth, kHeight);
        hints.draw(flat, kWidth, kHeight, known);
        messages.draw(flat, kWidth, kHeight);
        painter.draw(camera, items);
    }
    void run_errands() {
        while (errands.run_one()) {
        }
    }
    void settle(const Wishes& wishes) {
        int quiet = 0;
        for (int i = 0; quiet < 120; ++i) {
            CHECK(i < 5000);
            frame(wishes);
            run_errands();
            quiet = loader.state().all_there() && !items.empty() ? quiet + 1 : 0;
        }
    }
};

struct Result {
    std::vector<std::uint64_t> frames;  // requests in each
    std::uint64_t bytes = 0, all = 0;
    std::vector<heap::Place> places;
    std::uint64_t most() const { return std::ranges::max(frames); }
    std::uint64_t usual() const {
        std::vector<std::uint64_t> sorted = frames;
        std::ranges::nth_element(sorted, sorted.begin() + static_cast<std::ptrdiff_t>(sorted.size() / 2));
        return sorted[sorted.size() / 2];
    }
};

Result measure(Game& game, int frames, const Wishes& wishes) {
    Result out;
    out.frames.reserve(static_cast<std::size_t>(frames));
    heap::Record record;
    heap::Meter meter;
    for (int i = 0; i < frames; ++i) {
        meter.next_frame();
        game.frame(wishes);
        const heap::Count count = meter.next_frame();
        out.frames.push_back(count.asked);
        out.all += count.asked;
        out.bytes += count.bytes;
        record.pause();
        game.run_errands();
        record.go_on();
    }
    out.places = record.places();
    return out;
}

void tell(std::string_view what, const Result& result, std::size_t places) {
    const auto frames = static_cast<double>(result.frames.size());
    std::println("{}: {} requests in a usual frame, {} at most, {:.2f} on average with {:.0f} bytes", what, result.usual(), result.most(), static_cast<double>(result.all) / frames,
                 static_cast<double>(result.bytes) / frames);
    for (const heap::Place& place : result.places | std::views::take(places)) {
        std::string line;
        for (const std::string& function : place.functions) {
            line += (line.empty() ? "" : " < ") + function;
        }
        std::println("  {:7.3f} a frame, {:7.0f} bytes: {}", static_cast<double>(place.asked) / frames, static_cast<double>(place.bytes) / frames, line);
    }
}

struct Limit {
    std::uint64_t usual, most;
    double average;
};
bool within(const Result& result, const Limit& limit) {
    return result.usual() <= limit.usual && result.most() <= limit.most && static_cast<double>(result.all) <= limit.average * static_cast<double>(result.frames.size());
}

}  // namespace

int main(int argc, char** argv) {
    const std::size_t places = argc > 1 && std::string_view(argv[1]) == "all" ? 1000 : 12;
    bool good = true;
    const auto check = [&](std::string_view what, const Result& result, const Limit& limit) {
        tell(what, result, places);
        if (!within(result, limit)) {
            std::println(stderr, "{}: over the limit of {} usual, {} at most, {} on average", what, limit.usual, limit.most, limit.average);
            good = false;
        }
    };
    Game game;
    game.settle({});
    CHECK(game.player.walker().body.on_ground);
    const std::uint64_t scopes = profiler::scopes();
    check("standing still", measure(game, 600, {}), {0, 0, 0});
    // The profiler was at work in these frames too, and asked for nothing either.
    CHECK(ENGINE_PROFILER == 0 || profiler::scopes() - scopes >= 600 * 5);

    // North against a tower's wall.
    game.player.put({12, 0, 17});
    game.settle({.forward = 1});
    check("walking on the spot", measure(game, 600, {.forward = 1}), {0, 0, 0});
    CHECK(std::abs(place_of(game.player.walker().body.at).z - 16.3) < 0.01);

    // Slowly past the towers, for a minute: land comes and goes.
    game.player.put({20, 0, 0});
    game.settle({});
    const double from = place_of(game.player.walker().body.at).z;
    check("walking slowly", measure(game, 3600, {.forward = 0.25F}), {0, 10, 0.05});
    CHECK(from - place_of(game.player.walker().body.at).z > 50);

    game.known.clear();
    game.settle({});
    check("standing still, with the keys on the screen", measure(game, 600, {}), {0, 0, 0});
    return good ? 0 : 1;
}
