// Ten minutes at random on land that is being loaded: walking, jumping, flying, digging and building. Written down once, and
// played again on 1, 4 and 16 threads, loading late and in another order: the state after every second must be the same.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <chrono>
#include <format>
#include <print>
#include <random>
#include <stdexcept>
#include <thread>
#include <unistd.h>

#include "engine/hands/hands.hpp"
#include "engine/hands/played_game.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/known_land.hpp"
#include "engine/view/land_changes.hpp"
#include "engine/view/loaded_land.hpp"

using namespace engine;
namespace fs = std::filesystem;

namespace {

// Hills of stone with grass on them and a wall here and there. Each region numbers its kinds in an order of its own, so the
// numbers differ from run to run, as those of true regions do.
class Hills : public WorldSource {
public:
    bool ditch = false;  // the test makes the land a little different
    std::optional<Region> load(int x, int z) override {
        if (std::abs(x) > 2 || std::abs(z) > 2) {
            return std::nullopt;
        }
        Region region;
        region.low = {x * 512, -32, z * 512};
        region.high = {x * 512 + 512, 32, z * 512 + 512};
        region.names = (x + z) % 2 != 0 ? std::vector<std::string>{"nothing", "grass", "stone"} : std::vector<std::string>{"nothing", "stone", "grass"};
        const CellId stone = (x + z) % 2 != 0 ? 2 : 1, grass = static_cast<CellId>(3 - stone);
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            const Int3 at = box.place(i);
            Cells cells{};
            for (int cz = 0; cz < 32; ++cz) {
                for (int cx = 0; cx < 32; ++cx) {
                    const int wx = at.x * 32 + cx, wz = at.z * 32 + cz;
                    const int top = static_cast<int>(6 * std::sin(wx * 0.05) * std::cos(wz * 0.04)) + ((wx % 37 == 0 && wz % 5 != 0) ? 4 : 0) - (ditch && wx >= 20 && wx < 24 ? 1 : 0);
                    for (int cy = 0; cy < 32; ++cy) {
                        const int wy = at.y * 32 + cy;
                        cells[cell_index(cx, cy, cz)] = wy > top ? CellId{0} : wy == top ? grass : stone;
                    }
                }
            }
            region.sections.push_back(PackedSection::pack(cells));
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
};

class Blind : public Painter {
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

// Someone with hands on land that loads: what a game puts together from the engine's parts.
struct Game {
    Game(WorldSource& source, unsigned threads, const PlayerState& start) : errands(threads), jobs(threads), loader(source, painter, errands, rules()), changes(loader, land, jobs), player(start.feet) {
        player.frame(land, 0, {.turn_right = static_cast<float>(start.yaw), .turn_up = static_cast<float>(start.pitch)}, [](const Walker&, const Wishes&) {});
        hands.slot = start.slot;
        for (std::size_t i = 0; i < kRow; ++i) {
            hands.row[i] = start.row[i].empty() ? kUnknown : loader.names().number(start.row[i]);
        }
    }
    static LoadRules rules() {
        LoadRules out;
        out.full_detail = 64;
        out.view = 300;
        return out;
    }
    bool load() {
        loader.update(player.eye().at, player.walker().body.velocity);
        land.update(loader);
        return is_known(loader, player.walker().eye().at, kSurelyKnown);
    }
    void after_step(const Walker& walker, const Wishes& now) {
        {
            Ground ground(land.cells(), land.solids());
            step_hands(ground, land.hands(), hands, walker, {}, now, {}, 1.0F / 60, deed);
        }
        if (!deed.empty() && changes.change(deed) != 0) {
            ++deeds;
        }
        changes.end_step();
    }
    std::uint64_t hash() {
        return hash_of(player.walker(), hands, changes.fingerprint(), [this](CellId id) { return loader.names().name(id); });
    }

    Blind painter;
    Errands errands;
    Jobs jobs;
    WorldLoader loader;
    LoadedLand land;
    LandChanges changes;
    Hands hands;
    Deed deed;
    Player player;
    std::size_t deeds = 0;
};

void wait_for_land(Game& game) {
    for (int i = 0; !game.load(); ++i) {
        CHECK(i < 20'000);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

GameStart start_of_game() {
    GameStart out;
    out.player = {.feet = {8.5, 12, 8.5}, .yaw = 2, .pitch = -0.4};
    out.player.row[0] = "planks";
    out.player.row[1] = "grass";
    out.land = {{"0_0.vox", 17}, {"0_1.vox", 18}};
    return out;
}

// Frames of all lengths, and wishes that change now and then.
void record(const fs::path& path, int minutes) {
    Hills source;
    const GameStart start = start_of_game();
    Game game(source, 6, start.player);
    GameWriter writer(path, start);
    std::mt19937 dice(20'261'229);
    const auto part = [&](double from, double to) { return from + (to - from) * static_cast<double>(dice()) / 4294967295.0; };
    std::size_t steps = 0, waited = 0;
    Wishes wishes;
    double far = 0;
    while (steps < static_cast<std::size_t>(minutes) * 3600) {
        if (!game.load()) {
            ++waited;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        if (dice() % 40 == 0) {
            wishes = {.forward = static_cast<float>(part(-0.3, 1)), .right = static_cast<float>(part(-0.5, 0.5)), .jump = dice() % 3 == 0, .crouch = dice() % 6 == 0, .run = dice() % 2 == 0,
                      .fly = dice() % 4 == 0, .strike = dice() % 3 == 0, .use = dice() % 3 == 0, .pick = dice() % 9 == 0};
        }
        // Towards the middle again when it gets far away, so that the edge of the world is not all there is.
        const Place at = game.player.eye().at;
        far = std::max(far, std::hypot(at.x, at.z));
        wishes.turn_right = static_cast<float>(part(-0.06, 0.07));
        wishes.turn_up = static_cast<float>(part(-0.03, 0.03)) - game.player.walker().pitch * 0.01F - 0.004F;
        wishes.slot = dice() % 200 == 0 ? static_cast<int>(dice() % 3) : -1;
        wishes.scroll = dice() % 300 == 0 ? 1 : 0;
        game.player.frame(game.land, part(0, 0.04), wishes, [&](const Walker& walker, const Wishes& now) {
            game.after_step(walker, now);
            writer.step({now, walker.yaw, walker.pitch}, [&] { return game.hash(); });
            ++steps;
        });
    }
    std::println("{} steps written down, {} deeds, {:.0f} m from the middle at most, {} frames waited for land; {} bytes", steps, game.deeds, far, waited, fs::file_size(path));
    CHECK(game.deeds > 100 && far > 50);
}

// Returns the step at which something was first found to differ, or nothing.
std::optional<std::size_t> repeat(const PlayedGame& game, unsigned threads, bool ditch = false) {
    Hills source;
    source.ditch = ditch;
    Game again(source, threads, game.start.player);
    GameCheck check(game);
    for (const PlayedStep& step : game.steps) {
        wait_for_land(again);
        again.player.repeat(again.land, step.wishes, step.yaw, step.pitch);
        again.after_step(again.player.walker(), step.wishes);
        if (!check.step([&] { return again.hash(); })) {
            return check.steps();
        }
    }
    CHECK(check.steps() == game.steps.size());
    return std::nullopt;
}

void test_damage(const fs::path& path, const PlayedGame& whole) {
    std::ifstream in(path, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), {}};
    const fs::path other = path.string() + ".damaged";
    const auto write = [&](std::string_view what) { std::ofstream(other, std::ios::binary | std::ios::trunc).write(what.data(), static_cast<std::streamsize>(what.size())); };
    // A crash cuts it off anywhere: all whole seconds before are there.
    std::size_t most = 0;
    for (std::size_t length = bytes.size(); length > bytes.size() * 9 / 10; length -= 997) {
        write(std::string_view(bytes).substr(0, length));
        const PlayedGame cut = read_game(other);
        CHECK(cut.steps.size() == cut.hashes.size() * kStepsOfAPiece && cut.hashes.size() <= whole.hashes.size());
        CHECK(std::equal(cut.hashes.begin(), cut.hashes.end(), whole.hashes.begin()));
        CHECK((length == bytes.size()) == cut.problem.empty() || cut.hashes.size() < whole.hashes.size());
        most = std::max(most, cut.hashes.size());
    }
    CHECK(most == whole.hashes.size());
    std::mt19937 dice(5);
    std::size_t refused = 0;
    for (int i = 0; i < 300; ++i) {
        std::string spoiled = bytes;
        spoiled[i < 100 ? dice() % 200 : dice() % bytes.size()] ^= static_cast<char>(1U << dice() % 8);
        write(spoiled);
        try {
            const PlayedGame read = read_game(other);
            CHECK(!read.problem.empty() && read.hashes.size() < whole.hashes.size());
            CHECK(std::equal(read.hashes.begin(), read.hashes.end(), whole.hashes.begin()));
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    CHECK(refused > 0 && refused < 150);
    write("");
    CHECK(throws<std::runtime_error>([&] { read_game(other); }));
    fs::remove(other);
}

}  // namespace

int main() {
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
    constexpr int kMinutes = 1;
#else
    constexpr int kMinutes = 10;
#endif
    const fs::path path = fs::temp_directory_path() / ("replay_test_" + std::to_string(getpid()) + ".game");
    record(path, kMinutes);
    const PlayedGame game = read_game(path);
    CHECK(game.problem.empty() && game.steps.size() == static_cast<std::size_t>(kMinutes) * 3600 && game.start.land == start_of_game().land && game.start.player == start_of_game().player);
    for (const unsigned threads : {1U, 4U, 16U}) {
        const auto differs = repeat(game, threads);
        std::println("on {} threads: {}", threads, differs ? std::format("differs at step {}", *differs) : "the same");
        CHECK(!differs);
    }
    // A ditch one metre deep somewhere: it has to be found, or the test above would prove nothing.
    const auto differs = repeat(game, 4, true);
    CHECK(differs);
    std::println("on other land: differs at step {}", *differs);
    // And so does one wish.
    PlayedGame changed = game;
    changed.steps[1000].wishes.forward = changed.steps[1000].wishes.forward > 0.5F ? 0 : 1;
    CHECK(repeat(changed, 4) == 1020);
    test_damage(path, game);
    fs::remove(path);
}
