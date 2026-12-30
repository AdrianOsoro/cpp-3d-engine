// The saves of a game, and where they lie.
#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <system_error>

#include "engine/base/sealed_file.hpp"
#include "engine/change/world_save.hpp"

namespace engine {

namespace fs = std::filesystem;

bool SavedWorlds::is_good_name(std::string_view name) {
    const auto good = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == ' '; };
    return !name.empty() && name.size() <= 32 && name.front() != ' ' && name.back() != ' ' && std::ranges::all_of(name, good);
}

fs::path SavedWorlds::folder_of(std::string_view name) const {
    if (!is_good_name(name)) {
        throw std::invalid_argument("a world's name is made of 1 to 32 letters, digits, spaces and -");
    }
    return folder_ / name;
}

bool SavedWorlds::exists(std::string_view name) const {
    std::error_code ignored;
    return is_good_name(name) && (fs::exists(folder_ / name / "world", ignored) || fs::exists(older_of(folder_ / name / "world"), ignored));
}

std::vector<SavedWorlds::World> SavedWorlds::list() const {
    std::vector<World> worlds;
    std::error_code problem;
    for (fs::directory_iterator at(folder_, problem), end; !problem && at != end; at.increment(problem)) {
        const std::string name = at->path().filename().string();
        if (!exists(name)) {
            continue;
        }
        World world{name, fs::file_time_type::min()};
        for (const char* part : {"world", "changes", "kept"}) {  // a folder's time is that of the last new file in it
            std::error_code missing;
            if (const auto time = fs::last_write_time(at->path() / part, missing); !missing) {
                world.last_played = std::max(world.last_played, time);
            }
        }
        worlds.push_back(std::move(world));
    }
    std::ranges::sort(worlds, [](const World& a, const World& b) { return a.last_played != b.last_played ? a.last_played > b.last_played : a.name < b.name; });
    return worlds;
}

fs::path data_folder(std::string_view game) {
    // The rule of the desktops: a path that is not absolute is ignored.
    if (const char* data = std::getenv("XDG_DATA_HOME"); data != nullptr && data[0] == '/') {
        return fs::path(data) / game;
    }
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] != '/') {
        throw std::runtime_error("cannot tell where to save: HOME is not set");
    }
    return fs::path(home) / ".local/share" / game;
}

}  // namespace engine
