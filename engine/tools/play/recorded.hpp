// --record and --replay: a game is written down while someone plays, and played again without a window to compare it.
#pragma once

#include <filesystem>
#include <vector>

#include "engine/hands/played_game.hpp"
#include "engine/tools/play/options.hpp"

namespace tools {

// Every region file in the folder with its checksum. A recording has to find the same again: on other land the same steps lead elsewhere.
std::vector<engine::LandFile> land_in(const std::filesystem::path& folder);

// An empty folder of its own for a world that is not kept. A recorded game needs a save all the same, see engine/view/known_land.hpp.
class ThrownAway {
public:
    ThrownAway();  // throws std::runtime_error if none can be made
    ~ThrownAway();
    ThrownAway(const ThrownAway&) = delete;
    ThrownAway& operator=(const ThrownAway&) = delete;
    const std::filesystem::path& folder() const { return folder_; }

private:
    std::filesystem::path folder_;
};

// Plays the recording again, as fast as it goes, and says how it went. Returns what the program shall return: 0 if every second ends as it did then.
int replay(const Options& options);

}  // namespace tools
