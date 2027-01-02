// What the game says of the card's memory, after a --test and on F3: each kind that is known by itself and under its own name, and never as if it were all.
#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "engine/tests/check.hpp"
#include "engine/tools/play/measured.hpp"
#include "engine/tools/play/numbers.hpp"

using namespace engine;

int main() {
    const PictureNumbers drawn{.width = 320, .height = 200, .reserved_bytes = 134'000'000, .shadow_bytes = 99'000'000};
    std::string live;
    tools::write_numbers(live, drawn, {}, {}, LiveNumbers(), {}, Enlarge::fsr1, 1, false);

    const std::filesystem::path file = std::filesystem::temp_directory_path() / ("engine_play_numbers_test_" + std::to_string(getpid()));
    CHECK(std::freopen(file.c_str(), "w", stdout) != nullptr);
    tools::Measured measured;
    measured.note({.seconds = 0.01, .passed = 0.01}, {}, {});
    measured.print(drawn, {});
    std::fflush(stdout);
    std::ifstream written(file);
    const std::string printed{std::istreambuf_iterator<char>(written), {}};
    for (const std::string& said : {live, printed}) {
        CHECK(said.contains("134 MB on the card for the meshes of the land, 99 MB for shadow maps"));
    }
    std::filesystem::remove(file);
}
