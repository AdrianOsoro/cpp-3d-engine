// A saved game: only what differs from the region files, which are never written to. One small file for each region that was
// changed, and one for each other thing the game wants to keep, such as where the player stands.
//
// Every file is first written beside the old one, brought to the disk, and then takes its place; the one before it is kept as
// well. So a power cut costs what happened since the last save and never more, and if a disk spoils a file, the older one is
// used. All files have a version number and a checksum. The files of one save take their places together, see
// write_sealed_together(): a world where one region is newer than the next, or than the player's hands, never comes about.
//
// A save goes with the region files that it was made on, but those may be made anew from a better map. With each changed cell
// the save remembers what was there before. If the land is another one now, a change is put in only where that still fits; the
// others wait in the file, for a land where they do, and misfits() tells which they are.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/base/bytes.hpp"
#include "engine/base/errands.hpp"
#include "engine/change/changes.hpp"
#include "engine/voxel/names.hpp"
#include "engine/voxel/region_file.hpp"

namespace engine {

class WorldSave {
public:
    // Opens the save in this folder, or begins a new one there. `region_edge` is the width of a region in cells.
    WorldSave(std::filesystem::path folder, int region_edge);
    ~WorldSave();  // waits for errands under way; does not save
    WorldSave(const WorldSave&) = delete;
    WorldSave& operator=(const WorldSave&) = delete;

    // Region x, z has just been read from its file: puts in what was changed there. Called while loading, on any thread. Throws
    // std::runtime_error if the save was made by a newer program: then the region must not be used, or that work would be lost.
    void apply_to(int x, int z, Region& region);

    void note(std::span<const Change> done, const Names& names);

    // Saved changes that do not fit the land, in all regions that apply_to() has seen. Changing such a cell again settles it.
    struct Misfit {
        Int3 cell;
        std::string before, after;  // what was there when it was changed, and what it was changed to
    };
    std::vector<Misfit> misfits();

    // Anything else, by a name made of small letters, digits and -.
    void keep(std::string_view name, Bytes what);
    std::optional<Bytes> kept(std::string_view name);

    // Saves all that is new, now, and returns what went wrong, or nothing. What could not be saved is tried again next time.
    // Whatever ends the program, all that is saved together is there afterwards or nothing of it: note(), keep() and these two are called
    // by the same thread, between the steps, so that a save never holds half of a step.
    std::string save();
    // Once in each frame: every few seconds sends an errand that saves.
    void update(double seconds, Errands& errands);
    bool is_idle() const;  // no errand of update() is under way
    // What went wrong lately, for the player to see: each is told once.
    std::vector<std::string> take_problems();

private:
    struct Shared;
    std::shared_ptr<Shared> shared_;
    double since_save_ = 0;
};

// The saves of a game, each in a folder of its own.
class SavedWorlds {
public:
    struct World {
        std::string name;
        std::filesystem::file_time_type last_played;
    };
    explicit SavedWorlds(std::filesystem::path folder) : folder_(std::move(folder)) {}

    std::vector<World> list() const;  // last played first
    // Letters, digits, spaces and -, 1 to 32 of them, no space at either end.
    static bool is_good_name(std::string_view name);
    bool exists(std::string_view name) const;
    std::filesystem::path folder_of(std::string_view name) const;  // for WorldSave. Throws std::invalid_argument for a bad name

private:
    std::filesystem::path folder_;
};

// Where a program keeps what belongs to its user: $XDG_DATA_HOME/game, or ~/.local/share/game.
std::filesystem::path data_folder(std::string_view game);

}  // namespace engine
