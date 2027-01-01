// How the city looks when nothing is said about it: with edges smoothed over time, which the soft shade and the mirrors need.
#include "engine/tools/play/options.hpp"

#include <string>
#include <vector>

#include "engine/tests/check.hpp"

namespace {

tools::Options read(std::vector<std::string> words) {
    std::vector<char*> all;
    for (std::string& word : words) {
        all.push_back(word.data());
    }
    return tools::read_options(static_cast<int>(all.size()), all.data());
}

}  // namespace

int main() {
    const tools::Options usual = read({"engine_play"});
    CHECK(usual.smooth_over_time && !usual.smooth);
    const tools::Options samples = read({"engine_play", "--smooth", "2"});
    CHECK(!samples.smooth_over_time && samples.smooth == 2);
    const tools::Options last = read({"engine_play", "--smooth", "2", "--smooth", "time"});
    CHECK(last.smooth_over_time && !last.smooth);
}
