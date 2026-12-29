// Generates the capital, draws it, and builds it in Minecraft. Run without arguments for help.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <limits>
#include <map>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "app/explore.hpp"
#include "app/live.hpp"
#include "app/numbers.hpp"
#include "app/region_build.hpp"
#include "app/source.hpp"
#include "city/capital.hpp"
#include "net/bridge.hpp"
#include "net/send_extras.hpp"
#include "net/send_grid.hpp"
#include "render/render.hpp"
#include "validate/validate.hpp"

namespace {

constexpr std::string_view help = R"(usage:
  city render FOLDER VIEW...    draw views to PNG files; no server needed
  city explore PLAYER [--reach=N] [--most=N] [--keep]
                                keep building the endless world round this player; regions that an
                                older version built are built again, unless --keep is given
               --folder=WORLD   where that world lies on this computer: remembers there what is built
               --outwards       also build on from Flinders Street, ring by ring, while the player has all
                                they need, until the world takes --gigabytes=N (100); nothing at all is
                                built when the disk has less than --leave-free=N (50) left
               --then-stop      ends when nothing is left to build, instead of waiting for the player
               --changes-only   when a finished region is built again, send only the chunks that differ;
                                what players changed in the others stays
  city explore --around=X,Z     build the regions round this one, then stop
  city build [--verify]         generate the capital and build it on the running server;
                                --verify then reads every block back and compares it
  city verify [--players-build-there]
                                compare the region on the running server with a freshly generated one;
                                with the option, what changed after it was built is told but is no fault
  city live [--at X,Y,Z] [--seconds N] [--limits FILE]
                                fill the running server with traffic, people and animals round
                                every player, until stopped (in the real Victoria no
                                animals but dogs so far); --at pretends that a player is there;
                                how many comes from config/life.txt
  city check                    generate it twice and compare, then print what was built

views: map, map:Y (cut off above height Y), corner:0 to corner:3,
       near:CORNER,X,Y,Z,WIDTH            part of the city from a corner
       eye:X,Y,Z,TOX,TOY,TOZ              through someone's eyes
                                walk:X,Z,TOX,TOZ  what a player standing there sees

SEED=number changes the world's seed (default 1). REGION=X,Z picks the region for render, build and verify.
WORLD=victoria takes the real Victoria from the map tiles in data/tiles (or TILES=folder) instead of the invented world.)";

// The game's world ends 30 million blocks from its middle; regions stop a little before that.
constexpr int kFarthestRegion = 58'000;
constexpr int kMostReach = 16;  // over a thousand regions already
constexpr double kFarthestView = 100'000;

bool wants_victoria() {
    const char* name = std::getenv("WORLD");
    if (name == nullptr || std::string_view(name) == "invented") {
        return false;
    }
    if (std::string_view(name) != "victoria") {
        throw std::invalid_argument(std::format("WORLD must be victoria or invented, not {}", name));
    }
    return true;
}

Source chosen_source(std::uint64_t seed) {
    if (!wants_victoria()) {
        return invented_source(seed);
    }
    const char* tiles = std::getenv("TILES");
    return victoria_source(tiles != nullptr ? std::filesystem::path(tiles) : std::filesystem::path(PROJECT_DIR) / "data/tiles");
}

View parse_view(std::string_view text, const World& world) {
    const auto colon = text.find(':');
    const std::string_view kind = text.substr(0, colon);
    const auto n = colon == text.npos ? std::vector<double>{} : read_numbers(kind, text.substr(colon + 1), 0, -kFarthestView, kFarthestView);
    if (kind == "map" && n.size() <= 1) {
        return map_view(n.empty() ? world.top() : static_cast<int>(n[0]));
    }
    if (kind == "corner" && n.size() == 1) {
        return corner_view(static_cast<int>(n[0]) & 3);
    }
    if (kind == "near" && n.size() == 5) {
        return corner_view(static_cast<int>(n[0]) & 3, {n[1], n[2], n[3]}, n[4]);
    }
    if (kind == "eye" && n.size() == 6) {
        View view;
        view.from = {n[0], n[1], n[2]};
        view.to = {n[3], n[4], n[5]};
        view.field_of_view = 80;
        return view;
    }
    if (kind == "walk" && n.size() == 4) {
        // Standing on the highest ground here, at a player's eye level.
        int y = world.top() - 1;
        while (y > world.bottom() && world.get(world.x0() + static_cast<int>(n[0]), y, world.z0() + static_cast<int>(n[1])) == air) {
            --y;
        }
        View view;
        view.from = {n[0], y + 2.62, n[1]};
        view.to = {n[2], y + 4.0, n[3]};
        view.field_of_view = 80;
        return view;
    }
    throw std::invalid_argument("unknown view: " + std::string(text));
}

double seconds_since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// Reads every block and every word back from the server.
bool matches_world(Bridge& bridge, const World& world, bool players_build_there = false) {
    const ReadBack found = read_back(bridge, world);
    std::println("read the city back: {} blocks differ", found.blocks);
    const std::vector<PlacedExtra> extras = extras_of(world);
    // A sign nobody wrote on is blank on both sides, so comparing would never show it.
    const auto blank = std::ranges::count_if(extras, [](const PlacedExtra& extra) {
        const auto* sign = std::get_if<SignText>(&extra.what);
        return sign != nullptr && *sign == SignText{};
    });
    std::println("read {} signs, banners and books back: {} differ, {} signs are blank", extras.size(), found.words, blank);
    const std::size_t all = found.blocks + found.words;
    if (all > 0) {
        std::println("{} of these are in chunks that arrived as they should and changed afterwards, {} in chunks that are not of this version", found.changed_since, all - found.changed_since);
    }
    return all == (players_build_there ? found.changed_since : 0);
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);  // show progress at once, even through a pipe
    const std::vector<std::string_view> args(argv + 1, argv + argc);
    const std::string_view command = args.empty() ? "" : args[0];
    if (!(command == "explore" || command == "build" || command == "verify" || command == "check" || command == "live" || (command == "render" && args.size() >= 3))) {
        std::println(stderr, "{}", help);
        return 2;
    }
    try {
        const char* seed_text = std::getenv("SEED");
        const std::uint64_t seed = seed_text == nullptr ? 1 : read_number<std::uint64_t>("SEED", seed_text, 0, std::numeric_limits<std::uint64_t>::max());
        if (command == "live") {
            wants_victoria();  // refuses a world that does not exist
            return run_live(seed, std::span(args).subspan(1));
        }
        if (command == "explore") {
            ExploreOptions options;
            for (std::size_t i = 1; i < args.size(); ++i) {
                const std::string value(args[i]);
                const std::string_view number = args[i].substr(std::min(args[i].find('=') + 1, args[i].size()));
                if (value.starts_with("--around=")) {
                    const auto at = read_numbers("--around", number, 2, -kFarthestRegion, kFarthestRegion);
                    options.around = {at[0], at[1]};
                } else if (value.starts_with("--reach=")) {
                    options.reach = read_number("--reach", number, 0, kMostReach);
                } else if (value.starts_with("--most=")) {
                    options.most = read_number("--most", number, 1, std::numeric_limits<int>::max());
                } else if (value.starts_with("--folder=")) {
                    options.folder = std::string(number);
                } else if (value == "--then-stop") {
                    options.then_stop = true;
                } else if (value == "--outwards") {
                    options.outwards = true;
                } else if (value.starts_with("--gigabytes=")) {
                    options.most_gigabytes = read_number("--gigabytes", number, 1, 100'000);
                } else if (value.starts_with("--leave-free=")) {
                    options.least_free = read_number("--leave-free", number, 0, 100'000);
                } else if (value == "--changes-only") {
                    options.changes_only = true;
                } else if (value == "--keep") {
                    options.keep = true;
                } else if (!value.starts_with("--") && options.player.empty()) {
                    options.player = value;
                } else {
                    throw std::invalid_argument("unknown option: " + value);
                }
            }
            if (options.player.empty() && !options.around) {
                throw std::invalid_argument("explore needs a player's name, or --around=X,Z");
            }
            explore(chosen_source(seed), options);
            return 0;
        }
        auto start = std::chrono::steady_clock::now();
        // REGION=x,z picks another part of the endless world; the capital is 0,0.
        int region_x = 0, region_z = 0;
        if (const char* region = std::getenv("REGION"); region != nullptr) {
            const auto at = read_numbers("REGION", region, 2, -kFarthestRegion, kFarthestRegion);
            region_x = at[0];
            region_z = at[1];
        }
        const Source source = chosen_source(seed);
        CityPlan plan;
        std::unique_ptr<World> made;
        if (command == "check") {
            if (region_x != 0 || region_z != 0 || wants_victoria()) {
                throw std::invalid_argument("check only knows the capital so far");
            }
            made = std::make_unique<World>();
            plan = generate_capital(*made, seed);
        } else {
            if (const std::string missing = source.missing({region_x, region_z}); !missing.empty()) {
                throw std::runtime_error(std::format("region {},{} needs {}", region_x, region_z, missing));
            }
            made = source.make({region_x, region_z});
        }
        const World& world = *made;
        std::println("generated in {:.2f} s, {} block states", seconds_since(start), world.palette().states().size());

        if (command == "render") {
            const std::filesystem::path folder(args[1]);
            std::filesystem::create_directories(folder);
            const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
            for (std::size_t i = 2; i < args.size(); ++i) {
                start = std::chrono::steady_clock::now();
                const auto file = folder / std::format("{}-{}.png", i - 1, args[i].substr(0, args[i].find(':')));
                renderer.draw(parse_view(args[i], world), file);
                std::println("{} in {:.2f} s", file.string(), seconds_since(start));
            }
        } else if (command == "check") {
            World again;
            generate_capital(again, seed);
            for (int y = bottom_y; y < top_y; ++y) {
                for (int z = 0; z < region_size; ++z) {
                    for (int x = 0; x < region_size; ++x) {
                        if (world.get(x, y, z) != again.get(x, y, z)) {
                            std::println(stderr, "two runs differ at {} {} {}", x, y, z);
                            return 1;
                        }
                    }
                }
            }
            std::println("two runs with seed {} are identical", seed);
            const std::vector<Problem> problems = find_problems(world, plan);
            std::map<std::string, int> counts;
            for (const Problem& p : problems) {
                if (++counts[p.check] <= 12) {
                    std::println("{} at {} {} {}: {}", p.check, p.x, p.y, p.z, p.detail);
                }
            }
            for (const auto& [check, count] : counts) {
                std::println("total {}: {}", check, count);
            }
            return problems.empty() ? 0 : 1;
        } else if (command == "verify") {
            Bridge bridge;
            return matches_world(bridge, world, args.size() > 1 && args[1] == "--players-build-there") ? 0 : 1;
        } else {
            Bridge bridge;
            bridge.on_progress = [](const Progress& p) { std::println("  {:.1f} million blocks placed", static_cast<double>(p.blocks_placed) / 1e6); };
            const BuildResult result = build_region(bridge, world, source.arrival(world));
            std::println("placed {} blocks in {:.1f} s; slowest server tick {:.1f} ms", result.blocks_placed,
                         std::chrono::duration<double>(result.elapsed).count(),
                         std::chrono::duration<double, std::milli>(result.slowest_tick).count());
            if (args.size() > 1 && args[1] == "--verify") {
                return matches_world(bridge, world) ? 0 : 1;
            }
        }
        return 0;
    } catch (const RequestError& error) {
        std::println(stderr, "refused (error {}): {}", error.code, error.what());
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
    }
    return 1;
}
