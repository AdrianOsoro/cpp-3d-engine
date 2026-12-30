// Writes down a game of any kind while it is played, for Loop::replay() to play again: see Recordable in game.hpp. The file is that
// of base/recording.hpp. Its head:
//   text kMark, text title, u64 names_of_actions(), f64 seconds of a step, then what Recordable::write_start() wrote.
// Each piece is a second, and the last one may be shorter:
//   u32 number of steps; for each what step() got, then what write_step() wrote; after a whole second u64 fingerprint().
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

#include "engine/app/game.hpp"
#include "engine/base/bytes.hpp"
#include "engine/base/recording.hpp"
#include "engine/platform/action_table.hpp"

namespace engine {

struct RecordRules {
    std::string title;      // of the game
    ActionTable actions{};  // must be the same when it is played again: a step knows them by their places in this table
    double step = 1.0 / 60;
};

inline constexpr std::uint32_t kStepsOfASecond = 60;  // with steps of another length it is not quite a second

// Of the names in their order, the engine's own before the game's. Not of the keys, which each player may choose.
std::uint64_t names_of_actions(const ActionTable& actions);

class GameRecorder {
public:
    // Both this and after_step() throw std::runtime_error if the disk does not take it. The game must outlive the last call.
    GameRecorder(const std::filesystem::path& path, const RecordRules& rules, const Recordable& game);
    // Writes the steps after the last whole second, also the one that threw, without a fingerprint. Does not touch the game.
    ~GameRecorder();
    GameRecorder(const GameRecorder&) = delete;
    GameRecorder& operator=(const GameRecorder&) = delete;

    void before_step(const Actions& actions);
    void after_step();

private:
    void write_piece(const std::uint64_t* fingerprint);

    const Recordable& game_;
    RecordingWriter file_;
    ByteWriter second_;
    std::uint32_t steps_ = 0;  // in it
};

struct RecordedGame {
    Bytes start;          // for Recordable::begin_as()
    Recording recording;
};
// Throws std::runtime_error, with a sentence for the player, if it is of another game or of other actions.
RecordedGame read_recorded_game(const std::filesystem::path& path, const RecordRules& rules);
Actions read_actions(ByteReader& in);

}  // namespace engine
