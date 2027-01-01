#include "engine/tools/play/options.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>

#include "engine/tools/arguments.hpp"
#include "engine/tools/play/frame_heap.hpp"

namespace tools {

using namespace engine;

Options read_options(int argc, char** argv) {
    Options out;
    for (int i = 1; i < argc; ++i) {
        const std::string_view word = argv[i];
        const auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                throw std::invalid_argument(std::string(word) + " needs something after it");
            }
            return argv[++i];
        };
        if (word == "--from") {
            out.from = numbers(next());
            if (out.from.size() != 6) {
                throw std::invalid_argument("--from needs six numbers");
            }
        } else if (word == "--view") {
            out.view = numbers(next()).at(0);
        } else if (word == "--memory") {
            out.memory = numbers(next()).at(0);
        } else if (word == "--sharp") {
            const std::string_view share = next();
            out.sharp = share == "auto" ? 0 : std::clamp(numbers(share).at(0), 0.5, 1.0);
        } else if (word == "--enlarge") {
            const std::string_view how = next();
            if (how != "linear" && how != "fsr1") {
                throw std::invalid_argument("--enlarge is linear or fsr1");
            }
            out.enlarge = how == "linear" ? Enlarge::linear : Enlarge::fsr1;
        } else if (word == "--shadows") {
            out.shadows = next();
            if (out.shadows != "off" && out.shadows != "normal" && out.shadows != "fine") {
                throw std::invalid_argument("--shadows is off, normal or fine");
            }
        } else if (word == "--smooth") {
            const std::string how = next();
            out.smooth_over_time = how == "time";
            out.smooth = out.smooth_over_time ? std::nullopt : std::optional(static_cast<int>(numbers(how).at(0)));  // the last word counts
        } else if (word == "--through-walls") {
            out.through_walls = true;
        } else if (word == "--traces") {
            out.traces = next();
        } else if (word == "--borders") {
            out.borders = true;
        } else if (word == "--logs") {
            out.logs = next();
        } else if (word == "--creatures") {
            out.creatures = static_cast<std::size_t>(std::clamp(numbers(next()).at(0), 0.0, 20000.0));
        } else if (word == "--route") {
            out.route = numbers(next());
            if (out.route.empty() || out.route.size() % 2 != 0) {
                throw std::invalid_argument("--route needs x and z of each place");
            }
        } else if (word == "--settings") {
            out.settings = next();
        } else if (word == "--worlds") {
            out.worlds = next();
        } else if (word == "--list") {
            out.list = next();
        } else if (word == "--record") {
            out.record = next();
        } else if (word == "--replay") {
            out.replay = next();
        } else if (word == "--test") {
            out.test = numbers(next());
            out.picture = next();
            if (out.test.size() != 3) {
                throw std::invalid_argument("--test needs seconds, width and height");
            }
        } else if (word == "--most-requests") {
            out.most_requests = numbers(next()).at(0);
        } else if (word.starts_with("--")) {
            throw std::invalid_argument("unknown: " + std::string(word));
        } else {
            out.folder = word;
        }
    }
    if (!out.record.empty() && !out.replay.empty()) {
        throw std::invalid_argument("--record and --replay do not go together");
    }
    if (!out.record.empty() && out.through_walls) {
        throw std::invalid_argument("--through-walls cannot be recorded: nobody makes steps then");
    }
    if (!out.record.empty() && !out.worlds.empty()) {
        throw std::invalid_argument("--record plays in a new world that is not kept, so it does not go with --worlds");
    }
    if (out.most_requests && (!FrameHeap::kCounts || !out.is_test() || !out.list.empty())) {
        throw std::invalid_argument("--most-requests needs --test without a list, and a program built with ENGINE_COUNT_HEAP");
    }
    return out;
}

}  // namespace tools
