#include "engine/tools/smooth_street/views.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>

#include "engine/tools/arguments.hpp"

namespace street {

namespace {

constexpr std::array<NamedLook, 9> kLooks{{
    {"street", "the crossing as one sees it who stands there, towards the station", {.from = {12.1, 9.85, -34.0}, .to = {-20, 14.0, 8}, .degrees = 68, .hour = 9.0}},
    {"station", "the station with its dome from the crossing, in low sun", {.from = {13, 9.9, -26}, .to = {-17, 20, 14}, .degrees = 78, .hour = 8.2}},
    {"rain", "the same crossing wet after rain, as the lamps come on", {.from = {30, 9.8, -23}, .to = {-25, 17.5, 8}, .degrees = 72, .hour = 17.95, .wet = true}},
    {"above", "along Flinders Street to the west, from above", {.from = {96, 62, -4}, .to = {-60, 8, 22}, .degrees = 66, .hour = 15.5}},
    {"cathedral", "the cathedral from the station's steps", {.from = {8, 9.9, 9}, .to = {32, 31, -70}, .degrees = 72, .hour = 14.5}},
    {"square", "Federation Square from the middle of Swanston Street", {.from = {38, 12.2, 40}, .to = {110, 20, 10}, .degrees = 78, .hour = 15}},
    {"corner", "the corner house from the cathedral's side", {.from = {12, 9.8, -32}, .to = {-34, 14, -24}, .degrees = 70, .hour = 11}},
    {"bridge", "the bridge from the river, and the city behind it", {.from = {-60, 5, 205}, .to = {70, 12, 150}, .degrees = 70, .hour = 15}},
    {"plan", "straight down", {.from = {0, 420, 20.1}, .to = {0, 0, 20}, .degrees = 62, .hour = 13}},
}};

const NamedLook& find(std::string_view name) {
    const auto found = std::ranges::find(kLooks, name, &NamedLook::name);
    if (found == kLooks.end()) {
        throw std::invalid_argument("there is no view '" + std::string(name) + "'");
    }
    return *found;
}
engine::Place place_in(std::string_view text) {
    const std::vector<double> n = tools::numbers(text);
    if (n.size() != 3) {
        throw std::invalid_argument("a place has three numbers, as in 20,9.9,-36: " + std::string(text));
    }
    return {n[0], n[1], n[2]};
}
double number_in(std::string_view text, double least, double most) {
    const std::vector<double> n = tools::numbers(text);
    if (n.size() != 1 || !(n[0] >= least && n[0] <= most)) {
        throw std::invalid_argument(std::format("{} is not from {} to {}", text, least, most));
    }
    return n[0];
}

}  // namespace

std::span<const NamedLook> named_looks() { return kLooks; }

std::string usage() {
    std::string out =
        "engine_smooth_street [words]   the crossing of Flinders Street and Swanston Street in Melbourne, without cells\n"
        "  --view NAME                  one of those below; the words after it change it\n"
        "  --from X,Y,Z --to X,Y,Z      metres from the crossing: to the east, above the sea, to the south\n"
        "  --degrees D                  how much one sees from left to right\n"
        "  --time H                     hour of the day, 0 to 24, such as 17.5\n"
        "  --wet, --dry                 after rain, or not\n"
        "  --picture FILE.png           makes a picture and ends, without a window; --size 1920,1200\n"
        "  --pictures FOLDER            the same of each view below\n"
        "  --plain                      not smoothed over time\n"
        "  --count, --times N           tells how much is drawn, and how long N pictures take\n"
        "  --data FOLDER --cut FILE     where the map lies, and the piece cut out of it; --cut-anew cuts it again\n"
        "  --materials FOLDER           scanned surfaces, as smooth_street/materials/get.py fetches them\n"
        "  --cars FOLDER                cars for the kerb, as scripts/prepare-cars.sh makes them ready\n"
        "  --careful                    with Vulkan's own checks\n"
        "In the window: drag to look round, W A S D and the wheel to fly, E and Q up and down, Left and Right for the time of day, R for rain, 1 to 9 for these views:\n";
    for (const NamedLook& look : kLooks) {
        out += std::format("  {:<12} {}\n", look.name, look.what);
    }
    return out;
}

std::optional<Options> options_of(std::span<char* const> words, const std::filesystem::path& project) {
    Options out{.look = kLooks[0].look, .data = project / "data", .cut = project / "build/smooth-street/melbourne.cut", .materials = project / "build/smooth-street/materials", .people = project / "engine/tools/lab/people", .cars = project / "build/smooth-street/cars", .picture = {}, .folder = {}};
    if (const std::filesystem::path more = project / "build/smooth-street/people"; std::filesystem::exists(more)) {
        out.people = more;  // those of people/make.sh
    }
    for (std::size_t i = 0; i < words.size(); ++i) {
        const std::string_view word = words[i];
        const auto next = [&]() -> std::string_view {
            if (i + 1 >= words.size()) {
                throw std::invalid_argument(std::string(word) + " needs a word after it");
            }
            return words[++i];
        };
        if (word == "--help" || word == "-h") {
            return std::nullopt;
        }
        if (word == "--view") {
            out.look = find(next()).look;
        } else if (word == "--from") {
            out.look.from = place_in(next());
        } else if (word == "--to") {
            out.look.to = place_in(next());
        } else if (word == "--degrees") {
            out.look.degrees = static_cast<float>(number_in(next(), 5, 130));
        } else if (word == "--time") {
            out.look.hour = number_in(next(), 0, 24);
        } else if (word == "--wet" || word == "--dry") {
            out.look.wet = word == "--wet";
        } else if (word == "--picture") {
            out.picture = next();
        } else if (word == "--pictures") {
            out.folder = next();
        } else if (word == "--size") {
            const std::vector<double> n = tools::numbers(next());
            if (n.size() != 2 || !(std::ranges::min(n) >= 16 && std::ranges::max(n) <= 8192)) {
                throw std::invalid_argument("--size takes two numbers from 16 to 8192, as in 1920,1200");
            }
            out.width = static_cast<int>(n[0]), out.height = static_cast<int>(n[1]);
        } else if (word == "--plain") {
            out.smooth = false;
        } else if (word == "--careful") {
            out.careful = true;
        } else if (word == "--count") {
            out.count = true;
        } else if (word == "--times") {
            out.times = static_cast<int>(number_in(next(), 1, 100000));
        } else if (word == "--cars") {
            out.cars = next();
        } else if (word == "--materials") {
            out.materials = next();
        } else if (word == "--data") {
            out.data = next();
        } else if (word == "--cut") {
            out.cut = next();
        } else if (word == "--cut-anew") {
            out.cut_anew = true;
        } else {
            throw std::invalid_argument("what is '" + std::string(word) + "'?");
        }
    }
    if (length(out.look.to - out.look.from) < 0.01F) {
        throw std::invalid_argument("--from and --to are the same place");
    }
    return out;
}

}  // namespace street
