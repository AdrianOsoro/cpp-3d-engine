#include "app/live.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "app/numbers.hpp"
#include "life/life.hpp"
#include "net/life_bridge.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::chrono::milliseconds kStep{100};
constexpr int kGlideTicks = 3;                        // a little more than a step, so that movement never stops between two
constexpr std::chrono::seconds kReport{10}, kTryAgain{5};
// Ticks a second. How long a tick takes says little: while something is built, the builder fills every tick on purpose.
constexpr double kSlow = 18.5, kFullSpeed = 19.5;
constexpr double kLess = 0.8, kMore = 1.1, kFewest = 0.2;

struct Options {
    std::vector<Viewer> pretended;  // for trying it without players
    std::optional<double> seconds;
    std::string limits;  // another file than config/life.txt
};

Options read_options(std::span<const std::string_view> args) {
    Options options;
    for (std::size_t i = 0; i < args.size(); i += 2) {
        if (i + 1 >= args.size()) {
            throw std::invalid_argument(std::string(args[i]) + " needs a value");
        }
        const std::string value(args[i + 1]);
        if (args[i] == "--at") {
            constexpr double kWorldEnd = 29'999'000;
            const auto at = read_numbers("--at", value, 3, -kWorldEnd, kWorldEnd);
            options.pretended.push_back({"pretended " + std::to_string(options.pretended.size()), {at[0], at[1], at[2]}, 0, 0});
        } else if (args[i] == "--seconds") {
            options.seconds = read_number("--seconds", value, 0.0, 1e9);
        } else if (args[i] == "--limits") {
            options.limits = value;
        } else {
            throw std::invalid_argument("unknown option: " + std::string(args[i]) + " " + value);
        }
    }
    return options;
}

double milliseconds(std::chrono::microseconds time) { return std::chrono::duration<double, std::milli>(time).count(); }

// What parts of the living world want to keep, such as players' pets: one file for each, outside the world. A file is
// written beside the old one and then put in its place, so that a crash leaves one of the two whole.
class Memory {
public:
    explicit Memory(Life& life) : life_(life) {
        for (const auto& part : life.parts()) {
            std::ifstream in(file(*part));
            std::string text(std::istreambuf_iterator<char>(in), {});
            if (!part->remember(text)) {
                throw std::invalid_argument("cannot read " + file(*part).string());
            }
            kept_.push_back(std::move(text));
        }
    }
    void save_changes() {
        for (std::size_t i = 0; i < kept_.size(); ++i) {
            std::string text = life_.parts()[i]->keep();
            if (text == kept_[i]) {
                continue;
            }
            const auto path = file(*life_.parts()[i]);
            auto beside = path;
            beside += ".new";
            std::filesystem::create_directories(path.parent_path());
            {
                std::ofstream out(beside);
                out << text;
                if (!out.flush()) {
                    throw std::invalid_argument("cannot write " + beside.string());
                }
            }
            std::filesystem::rename(beside, path);
            kept_[i] = std::move(text);
        }
    }

private:
    static std::filesystem::path file(const Part& part) {
        const char* chosen = std::getenv("MC_PLAYERS_FOLDER");
        return std::filesystem::path(chosen != nullptr && *chosen != '\0' ? chosen : PROJECT_DIR "/players") / (std::string(part.name()) + ".txt");
    }
    Life& life_;
    std::vector<std::string> kept_;
};

// Runs until the connection breaks or the time is over.
void keep_alive(std::uint64_t seed, const Limits& limits, const Options& options) {
    LifeBridge bridge;
    Life life(seed, limits);
    Memory memory(life);
    bridge.define_models(life.fleet().models);
    bridge.status();  // starts its measurements
    std::println("connected; {} models of vehicles defined", life.fleet().models.size());

    Answers answers;
    answers.viewers = options.pretended;
    double busyness = 1;
    long late = 0, steps = 0;
    const auto start = Clock::now();
    auto next = start, report = start + kReport;
    while (true) {
        const Orders orders = life.step(answers);
        answers = bridge.carry_out(orders, kGlideTicks);
        answers.viewers.insert(answers.viewers.end(), options.pretended.begin(), options.pretended.end());
        ++steps;
        const auto now = Clock::now();
        const bool over = options.seconds && std::chrono::duration<double>(now - start).count() >= *options.seconds;
        if (now >= report || over) {
            const double seconds = std::chrono::duration<double>(now - report + kReport).count();
            report = now + kReport;
            const ServerStatus status = bridge.status();
            const double tick = milliseconds(status.average_tick), rate = status.ticks / seconds;
            if (over) {
                // The last stretch is shorter than the others, so it says nothing.
            } else if (rate < kSlow) {
                busyness = std::max(kFewest, busyness * kLess);
            } else if (rate > kFullSpeed) {
                busyness = std::min(1.0, busyness * kMore);
            }
            life.set_busyness(busyness);
            memory.save_changes();
            std::println("{} players: {}\n  server: {} things of {} entities, {:.1f} ticks a second of {:.1f} ms on average, {:.1f} at worst; {} of {} steps late; filled to {:.0f}%", answers.viewers.size(), life.summary(),
                         status.things, status.entities, rate, tick, milliseconds(status.slowest_tick), late, steps, busyness * 100);
            for (const Viewer& viewer : answers.viewers) {
                std::println("  within 48 blocks of {}: {} people, {} vehicles, {} animals", viewer.name, life.people_near(viewer.at, 48), life.vehicles_near(viewer.at, 48), life.animals_near(viewer.at, 48));
            }
            late = steps = 0;
        }
        if (over) {
            return;
        }
        next += kStep;
        if (now > next) {
            ++late;
            next = now;  // better a little slow than in leaps
        }
        std::this_thread::sleep_until(next);
    }
}

}  // namespace

int run_live(std::uint64_t seed, std::span<const std::string_view> args) {
    const Options options = read_options(args);
    const std::filesystem::path config = std::filesystem::path(PROJECT_DIR) / "config/life.txt";
    std::ifstream file(options.limits.empty() ? config : std::filesystem::path(options.limits));
    if (!file) {
        throw std::invalid_argument("cannot read the limits");
    }
    const Limits limits = read_limits(file);
    std::println("bringing the world with seed {} to life; stop with Ctrl+C, and everyone goes home", seed);
    while (true) {
        try {
            keep_alive(seed, limits, options);
            return 0;
        } catch (const RequestError& error) {
            std::println(stderr, "refused (error {}): {}", error.code, error.what());
        } catch (const ConnectionError& error) {
            std::println(stderr, "no connection: {}", error.what());
        }
        if (options.seconds) {
            return 1;
        }
        std::println("trying again in {} seconds", kTryAgain.count());
        std::this_thread::sleep_for(kTryAgain);
    }
}
