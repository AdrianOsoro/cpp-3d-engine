#include "engine/tools/play/explain.hpp"

#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <string>

#include "engine/base/log.hpp"
#include "engine/base/profiler.hpp"

namespace tools {

using namespace engine;

void explain(double frame, const std::filesystem::path& folder, Errands& errands) {
    static int number = 0;
    const std::filesystem::path file = folder / std::format("frame_{}.json", ++number);
    const auto found = profiler::slowest_within("frame");
    std::println("a frame of {:.0f} ms{}: {}", frame * 1000, found ? std::format(", {:.0f} of them in \"{}\"", found->seconds * 1000, found->name) : "", file.string());
    errands.send([file] {
        const Timed timed("errand: write a trace");
        try {
            std::filesystem::create_directories(file.parent_path());
            profiler::write_trace(file);
        } catch (const std::exception& error) {
            log_warning("traces", "{}", error.what());
        }
    });
}

}  // namespace tools
