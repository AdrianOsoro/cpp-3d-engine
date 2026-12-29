// What a player did, step by step, so that the same game can be played again and compared. Everything that moves hangs only
// on the steps, so the same steps on the same land must lead to the same state on every run, whatever the frames, the threads
// and the disk do. It holds for one build on one kind of processor.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "engine/base/recording.hpp"
#include "engine/hands/hands.hpp"
#include "engine/hands/player_state.hpp"
#include "engine/physics/walker.hpp"

namespace engine {

struct PlayedStep {
    Wishes wishes;             // as the step got them: turning has happened before
    float yaw = 0, pitch = 0;  // where the player looked during it
};

// All that the next step depends on. `changes` stands for what was done to the land, `others` for all else that moves (see
// Creatures::fingerprint()), and name_of(id) says what a number in the
// hands' row means, since numbers differ from run to run.
std::uint64_t hash_of(const Walker& walker, const Hands& hands, std::uint64_t changes, std::uint64_t others, const std::function<std::string(CellId)>& name_of);

// A file of the world and its checksum: on other land the same steps lead elsewhere.
struct LandFile {
    std::string name;
    std::uint64_t sum = 0;
    friend bool operator==(const LandFile&, const LandFile&) = default;
};
struct GameStart {
    PlayerState player;
    std::vector<LandFile> land;
    std::uint32_t others = 0;  // how many creatures there are to be
};

inline constexpr std::size_t kStepsOfAPiece = 60;  // a second

class GameWriter {
public:
    GameWriter(const std::filesystem::path& path, const GameStart& start);
    // After each step; hash() is asked for once a second. Throws std::runtime_error if the disk does not take it.
    void step(const PlayedStep& done, const std::function<std::uint64_t()>& hash);

private:
    RecordingWriter file_;
    ByteWriter piece_;
    std::size_t steps_ = 0;
};

struct PlayedGame {
    GameStart start;
    std::vector<PlayedStep> steps;
    std::vector<std::uint64_t> hashes;  // after every kStepsOfAPiece steps
    std::string problem;                // not empty if the file's end was cut off or damaged
};
PlayedGame read_game(const std::filesystem::path& path);

// Compares while a game is played again: give it every step's hash() in the same way as to the writer.
class GameCheck {
public:
    explicit GameCheck(const PlayedGame& game) : game_(game) {}
    // False as soon as something differs. It happened within the last kStepsOfAPiece steps before steps().
    bool step(const std::function<std::uint64_t()>& hash);
    std::size_t steps() const { return steps_; }

private:
    const PlayedGame& game_;
    std::size_t steps_ = 0;
};

}  // namespace engine
