#include "life/air_settings.hpp"

#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>

namespace sense {

AirSettings read_air_settings(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("cannot read " + path);
    }
    AirSettings out;
    struct Rule {
        double least, most;
        std::function<void(double)> set;
    };
    const std::map<std::string, Rule> rules{
        {"day_minutes", {1, 1440, [&](double v) { out.day_minutes = v; }}},
        {"sounds", {0, 1, [&](double v) { out.sounds = v != 0; }}},
        {"sounds_per_second", {1, 20, [&](double v) { out.sounds_per_second = v; }}},
        {"volume", {0, 200, [&](double v) { out.volume = v / 100; }}},
        {"sights", {0, 1, [&](double v) { out.sights = v != 0; }}},
        {"particles_per_second", {0, 1000, [&](double v) { out.particles_per_second = v; }}},
        {"weather", {0, 1, [&](double v) { out.weather = v != 0; }}},
        {"lit_windows", {0, 1, [&](double v) { out.windows = v != 0; }}},
        {"fireworks_every", {0, 365, [&](double v) { out.fireworks_every = static_cast<int>(v); }}},
    };
    std::string line;
    for (int number = 1; std::getline(file, line); ++number) {
        std::istringstream words(line.substr(0, line.find('#')));
        std::string name, rest;
        double value = 0;
        if (!(words >> name)) {
            continue;
        }
        const auto rule = rules.find(name);
        if (rule == rules.end() || !(words >> value) || (words >> rest) || value < rule->second.least || value > rule->second.most) {
            throw std::runtime_error(std::format("{}, line {}: cannot use \"{}\"", path, number, line));
        }
        rule->second.set(value);
    }
    return out;
}

}  // namespace sense
