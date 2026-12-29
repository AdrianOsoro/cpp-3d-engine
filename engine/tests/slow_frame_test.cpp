// Somebody walks through the true city beside Flinders Street Station while it is being loaded, and one frame is made slow on
// purpose. The profiler has to name the part that did it, and the file has to show it.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <print>
#include <string>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/profiler.hpp"
#include "engine/base/thread_name.hpp"
#include "engine/base/timing.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/loaded_land.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

// Keeps nothing, and is slow with one mesh when told to be.
class Stumbling : public Painter {
public:
    int stumble_in = -1;  // meshes from now
    std::size_t kept = 0;
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override {
        if (stumble_in >= 0 && stumble_in-- == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
        return static_cast<MeshHandle>(kept++);
    }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

void walk(const fs::path& regions, const fs::path& file) {
    replica::RegionFolder world(regions, fs::path(PROJECT_DIR) / "config/block_colours.txt");
    Stumbling painter;
    Errands errands(4);
    LoadRules rules;
    rules.view = 600;
    WorldLoader loader(world, painter, errands, rules);
    LoadedLand land;
    Player player({24.5, 12, -35.5});
    std::vector<DrawItem> items;
    profiler::SlowFrames slow(0.25, 0);  // with sanitizers many frames take over 33 ms by themselves
    FrameTimer timer;
    timer.next_frame();
    int named = 0;
    for (int i = 0; i < 3000 && named == 0; ++i) {
        const Timed frame("frame");
        const double seconds = timer.next_frame();
        if (slow.is_worth_a_file(seconds) && painter.stumble_in == -1 && painter.kept > 50) {
            const auto found = profiler::slowest_within("frame");
            CHECK(found);
            std::println("frame {} took {:.1f} ms, {:.1f} of them in \"{}\"", i, seconds * 1000, found->seconds * 1000, found->name);
            CHECK(found->name == "hand meshes to the painter" && found->seconds > 0.29);
            ++named;
        }
        if (painter.kept > 50 && painter.stumble_in == -1) {
            painter.stumble_in = 3;
        }
        loader.update(player.eye().at, player.walker().body.velocity);
        land.update(loader);
        player.frame(land.cells(), land.solids(), seconds, {.forward = 1});
        const Eye eye = player.eye();
        const engine::Vec3 ahead = eye.forward();
        loader.choose(Camera::looking(eye.at, {eye.at.x + static_cast<double>(ahead.x), eye.at.y, eye.at.z + static_cast<double>(ahead.z)}, 80, 160, 90), items);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    CHECK(named == 1);
    profiler::write_trace(file);
}

}  // namespace

int main() {
    const fs::path tiles = fs::path(PROJECT_DIR) / "data/tiles";
    if (!fs::exists(tiles / "0_-1.bin")) {
        std::println("skipped: no map data here");
        return 77;
    }
    name_this_thread("frames");
    const fs::path place = fs::temp_directory_path() / ("slow_frame_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(place);
    {
        Jobs jobs;
        const real::Tile tile = real::load_tile(tiles, 0, -1);
        const real::Span span = real::span_of(tile);
        World city(0, -1, span.bottom, span.top);
        real::build_real_region(city, tile, real::load_lines(tiles, 0, -1));
        save_region(place / "0_-1.vox", replica::region_of(city, jobs));
    }
    walk(place, place / "trace.json");
    std::ifstream file(place / "trace.json");
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    for (const char* const name : {"\"frame\"", "\"step\"", "\"errand: read a region\"", "\"errand: mesh\"", "\"hand meshes to the painter\"", "\"frames\"", "\"errands 1\""}) {
        CHECK(text.contains(name));
    }
    fs::remove_all(place);
}
