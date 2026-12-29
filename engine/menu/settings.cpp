#include "engine/menu/settings.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <fstream>
#include <optional>

namespace engine {

namespace {

std::string_view trimmed(std::string_view text) {
    constexpr std::string_view kBlank = " \t\r";
    const std::size_t first = text.find_first_not_of(kBlank);
    return first == std::string_view::npos ? std::string_view() : text.substr(first, text.find_last_not_of(kBlank) - first + 1);
}

std::optional<double> number(std::string_view text) {
    double value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc() && end == text.data() + text.size() && std::isfinite(value) ? std::optional(value) : std::nullopt;
}

}  // namespace

std::string to_text(const Settings& s) {
    std::string out = std::format("view = {}\nshare = {}\nshadows = {}\nmouse = {}\nmouse_turned = {}\nfull_screen = {}\nfollow_beat = {}\nmost_frames = {}\n", s.view, s.share, s.shadows, s.mouse, s.mouse_turned ? "yes" : "no", s.full_screen ? "yes" : "no",
                                  s.follow_beat ? "yes" : "no", s.most_frames);
    out += s.bindings.to_text();
    for (const std::string& key : s.known_keys) {
        out += "known = " + key + "\n";
    }
    return out;
}

Settings settings_from(std::string_view text, const Settings& usual) {
    Settings out = usual;
    Bindings::Reader bindings(out.bindings);
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        const std::size_t middle = line.find('=');
        if (middle == std::string_view::npos) {
            continue;
        }
        const std::string_view name = trimmed(line.substr(0, middle)), value = trimmed(line.substr(middle + 1));
        const std::optional<double> amount = number(value);
        const bool answers = value == "yes" || value == "no";
        if (name == "view" && amount) {
            out.view = std::clamp(*amount, 128.0, 8192.0);
        } else if (name == "share" && amount) {
            out.share = *amount <= 0 ? 0 : std::clamp(*amount, 0.5, 1.0);
        } else if (name == "shadows" && (value == "off" || value == "normal" || value == "fine")) {
            out.shadows = value;
        } else if (name == "mouse" && amount) {
            out.mouse = std::clamp(*amount, 0.1, 10.0);
        } else if (name == "mouse_turned" && answers) {
            out.mouse_turned = value == "yes";
        } else if (name == "full_screen" && answers) {
            out.full_screen = value == "yes";
        } else if (name == "follow_beat" && answers) {
            out.follow_beat = value == "yes";
        } else if (name == "most_frames" && amount) {
            out.most_frames = *amount <= 0 ? 0 : std::clamp(*amount, 10.0, 1000.0);
        } else if (name.starts_with("control ")) {
            bindings.line(trimmed(name.substr(8)), value);
        } else if (name == "known" && !value.empty()) {
            out.known_keys.emplace(value);
        }
    }
    return out;
}

std::filesystem::path settings_folder(std::string_view game) {
    const auto absolute = [](const char* name) {
        const char* const value = std::getenv(name);
        const std::filesystem::path path = value == nullptr ? "" : value;
        return path.is_absolute() ? path : std::filesystem::path();  // the XDG rules say to pass over any other
    };
    if (const std::filesystem::path config = absolute("XDG_CONFIG_HOME"); !config.empty()) {
        return config / game;
    }
    const std::filesystem::path home = absolute("HOME");
    return home.empty() ? home : home / ".config" / game;
}

Settings load_settings(const std::filesystem::path& file, const Settings& usual) {
    std::ifstream in(file, std::ios::binary);
    std::string text;
    if (in) {
        text.resize(1 << 16);  // more than anyone writes by hand
        in.read(text.data(), static_cast<std::streamsize>(text.size()));
        text.resize(static_cast<std::size_t>(std::max<std::streamsize>(0, in.gcount())));
    }
    return settings_from(text, usual);
}

bool save_settings(const std::filesystem::path& file, const Settings& settings) {
    if (file.empty()) {
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::filesystem::path fresh = file;
    fresh += ".new";
    std::ofstream out(fresh, std::ios::binary);
    out << to_text(settings);
    out.close();
    if (!out) {
        std::filesystem::remove(fresh, error);
        return false;
    }
    std::filesystem::rename(fresh, file, error);
    return !error;
}

}  // namespace engine
