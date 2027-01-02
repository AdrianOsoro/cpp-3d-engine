#include "engine/tools/view_model/options.hpp"

#include <charconv>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/view/texture.hpp"

namespace viewer {

const std::string_view kUsage = R"(engine_view_model MODEL.glb|.gltf|.shape or SCENE.scene, and if wanted:
  --picture OUT.png     draws this picture and ends, without a window
  --size WxH            of the picture or the window; 1280x800
  --from YAW,PITCH,DISTANCE  degrees and metres. 0,0: from the front; 90,0: its right side; 0,40: from above. Without the distance all of it is seen
  --time HH:MM          of a day in autumn in Melbourne; 14:00
  --bare                without the ground
  --one-number          each material with one number for all of it, as the lab draws it, and not point by point
  --whole               all triangles of a .shape, however far away it is, and not one of its simpler levels
  --no-smoothing        edges are not smoothed over time, and so without soft shade in corners and without mirror images
  --movement N          of those that the model has, from 1
  --second S            how far that movement has come, for a picture
  --careful             lets SDL and Vulkan's checks look at every call
  --close-after S       closes the window after so many seconds
In the window: drag with the mouse to turn, wheel to come nearer, Left and Right for the time of day, S smoothing, N next movement, Space stand still, Escape close.)";

namespace {

[[noreturn]] void wrong(std::string_view option, std::string_view value, std::string_view wanted) {
    throw std::invalid_argument(std::string(option) + " " + std::string(value) + ": it has to be " + std::string(wanted));
}

std::optional<double> number(std::string_view text) {
    double out = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc{} && end == text.data() + text.size() && std::isfinite(out) ? std::optional(out) : std::nullopt;
}
std::optional<std::vector<double>> numbers(std::string_view text, char between) {
    std::vector<double> out;
    for (bool more = true; more;) {
        const std::size_t end = text.find(between);
        const std::optional<double> one = number(text.substr(0, end));
        if (!one) {
            return std::nullopt;
        }
        out.push_back(*one);
        more = end != std::string_view::npos;
        text.remove_prefix(more ? end + 1 : text.size());
    }
    return out;
}
bool is_whole(double value, double least, double most) { return value >= least && value <= most && value == std::floor(value); }

void take(Options& to, std::string_view option, std::string_view value) {
    if (option == "--picture") {
        to.picture = value;
    } else if (option == "--size") {
        const auto size = numbers(value, 'x');
        if (!size || size->size() != 2 || !is_whole((*size)[0], 1, engine::kMostTextureEdge) || !is_whole((*size)[1], 1, engine::kMostTextureEdge)) {
            wrong(option, value, "two whole numbers such as 1280x800, each at most " + std::to_string(engine::kMostTextureEdge));
        }
        to.width = static_cast<int>((*size)[0]), to.height = static_cast<int>((*size)[1]);
    } else if (option == "--from") {
        constexpr double kFarthest = 1e6;
        const auto from = numbers(value, ',');
        if (!from || from->size() < 2 || from->size() > 3 || (from->size() == 3 && !((*from)[2] > 0 && (*from)[2] <= kFarthest))) {
            wrong(option, value, "two angles in degrees and perhaps a distance in metres, such as 30,15,6");
        }
        to.from = {.yaw = (*from)[0], .pitch = (*from)[1], .distance = from->size() == 3 ? (*from)[2] : 0};
    } else if (option == "--time") {
        const auto time = numbers(value, ':');
        if (!time || time->size() != 2 || !is_whole((*time)[0], 0, 23) || !is_whole((*time)[1], 0, 59)) {
            wrong(option, value, "a time of day from 0:00 to 23:59");
        }
        to.hour = (*time)[0] + (*time)[1] / 60;
    } else if (option == "--movement") {
        const auto which = number(value);
        if (!which || !is_whole(*which, 1, 1e6)) {
            wrong(option, value, "a whole number from 1");
        }
        to.movement = static_cast<std::size_t>(*which) - 1;
    } else if (option == "--second" || option == "--close-after") {
        const auto seconds = number(value);
        if (!seconds || *seconds < 0) {
            wrong(option, value, "a number of seconds");
        }
        (option == "--second" ? to.second : to.close_after.emplace()) = *seconds;
    } else {
        throw std::invalid_argument("there is no option " + std::string(option));
    }
}

}  // namespace

std::optional<Options> options_of(std::span<char* const> words) {
    Options out;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const std::string_view word = words[i];
        if (word == "--help" || word == "-h") {
            return std::nullopt;
        }
        if (word == "--bare") {
            out.bare = true;
        } else if (word == "--one-number") {
            out.materials = Materials::one_number;
        } else if (word == "--no-smoothing") {
            out.smooth = false;
        } else if (word == "--whole") {
            out.whole = true;
        } else if (word == "--careful") {
            out.careful = true;
        } else if (word.starts_with("--")) {
            if (i + 1 == words.size()) {
                take(out, word, "");
            } else {
                take(out, word, words[++i]);
            }
        } else if (out.file.empty()) {
            out.file = word;
        } else {
            throw std::invalid_argument("only one file at a time: " + out.file.string() + " or " + std::string(word));
        }
    }
    return out.file.empty() ? std::nullopt : std::optional(out);
}

}  // namespace viewer
