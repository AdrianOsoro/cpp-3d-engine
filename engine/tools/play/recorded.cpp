#include "engine/tools/play/recorded.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <format>
#include <print>
#include <span>
#include <stdexcept>
#include <system_error>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/bytes.hpp"
#include "engine/base/errands.hpp"
#include "engine/base/files.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/tools/play/session.hpp"

namespace tools {

using namespace engine;

namespace {

constexpr double kLongestWait = 60;  // seconds for the land of one step; then it will never come

class NoPainter : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

}  // namespace

std::vector<LandFile> land_in(const std::filesystem::path& folder) {
    std::vector<LandFile> out;
    for (const auto& file : std::filesystem::directory_iterator(folder)) {
        if (file.path().extension() == ".vox") {
            // The checksum of its head. That holds the checksums of all else, so it stands for the whole file: engine/voxel/region_file.hpp.
            const Bytes sum = InputFile(file.path()).read(12, 8);
            out.push_back({file.path().filename().string(), ByteReader(sum).number<std::uint64_t>()});
        }
    }
    std::ranges::sort(out, {}, &LandFile::name);
    return out;
}

ThrownAway::ThrownAway() {
    // Only a folder that did not exist before is taken, for it is deleted afterwards.
    const std::filesystem::path place = std::filesystem::temp_directory_path();
    for (int i = 1; i <= 1000; ++i) {
        folder_ = place / std::format("engine_play_world_{}", i);
        std::error_code error;
        if (std::filesystem::create_directory(folder_, error)) {
            return;
        }
        if (error) {
            throw std::runtime_error(std::format("no place for the world of a recording: {}: {}", folder_.string(), error.message()));
        }
    }
    throw std::runtime_error(std::format("no place for the world of a recording: {} is full of old ones, engine_play_world_1 and so on", place.string()));
}

ThrownAway::~ThrownAway() {
    std::error_code error;
    std::filesystem::remove_all(folder_, error);
}

int replay(const Options& options) {
    const PlayedGame game = read_game(options.replay);
    if (!game.problem.empty()) {
        std::println("{}: {}. The {} whole seconds before that are played", options.replay.string(), game.problem, game.hashes.size());
    }
    if (game.start.land != land_in(options.folder)) {
        std::println(stderr, "The regions in {} are not those of the recording", options.folder.string());
        return 1;
    }
    const ThrownAway save;
    replica::RegionFolder world(options.folder, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    NoPainter painter;
    Jobs jobs;
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = options.view.value_or(600);  // nobody looks, so only as far as anything moves
    rules.memory = static_cast<std::size_t>(options.memory * 1e6);
    Session session("", save.folder(), world, painter, errands, jobs, rules, options.from, false, game.start.others, &game.start.player);
    GameCheck check(game);
    const Stopwatch watch;
    for (const PlayedStep& step : game.steps) {
        const Stopwatch waiting;
        while (!session.repeat(step)) {
            if (waiting.seconds() > kLongestWait) {
                std::println(stderr, "the land for step {} does not come; is --memory too small?", check.steps() + 1);
                return 1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!check.step([&] { return session.hash(); })) {
            std::println("differs: it began within the last {} steps before step {}, second {}", kStepsOfAPiece, check.steps(), check.steps() / kStepsOfAPiece);
            return 1;
        }
    }
    std::println("the same after each of {} seconds with {} creatures, played in {:.1f} s", game.hashes.size(), session.creatures(), watch.seconds());
    return 0;
}

}  // namespace tools
