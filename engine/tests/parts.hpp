// For long tests: ctest runs the parts side by side. Without words a program checks everything; with names, those parts;
// "complete" and names makes sure that no part was left out in CMakeLists.txt.
#pragma once

#include <algorithm>
#include <span>
#include <string_view>
#include <vector>

#include "engine/tests/check.hpp"

namespace engine {

struct Part {
    std::string_view name;
    void (*run)();
};

inline void run_parts(std::span<const Part> parts, int argc, char** argv) {
    const std::vector<std::string_view> words(argv + 1, argv + argc);
    if (!words.empty() && words.front() == "complete") {
        CHECK(words.size() == parts.size() + 1);
        for (const Part& part : parts) {
            CHECK(std::ranges::find(words, part.name) != words.end());
        }
        return;
    }
    for (const std::string_view word : words) {
        CHECK(std::ranges::find(parts, word, &Part::name) != parts.end());
    }
    for (const Part& part : parts) {
        if (words.empty() || std::ranges::find(words, part.name) != words.end()) {
            part.run();
        }
    }
}

}  // namespace engine
