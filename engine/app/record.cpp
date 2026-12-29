#include "engine/app/record.hpp"

#include <bit>
#include <format>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

#include "engine/base/quietly.hpp"

namespace engine {

namespace {

constexpr std::string_view kMark = "any game 1";  // the number goes up when the pieces change

static_assert(kMostControls == 64, "one bit for each");
std::uint64_t bits_of(const std::array<bool, kMostControls>& all) {
    std::uint64_t out = 0;
    for (std::size_t i = 0; i < kMostControls; ++i) {
        out |= std::uint64_t{all[i]} << i;
    }
    return out;
}
void set_bits(std::array<bool, kMostControls>& all, std::uint64_t bits) {
    for (std::size_t i = 0; i < kMostControls; ++i) {
        all[i] = (bits >> i & 1) != 0;
    }
}

// All that the loop fills in for a step.
void write_actions(ByteWriter& out, const Actions& actions) {
    for (const float value : {actions.forward, actions.right, actions.turn_right, actions.turn_up}) {
        out.number(std::bit_cast<std::uint32_t>(value));
    }
    out.number(bits_of(actions.held));
    out.number(bits_of(actions.pressed));
    out.signed_number(actions.slot);
    out.signed_number(actions.scroll);
}

Bytes head_of(const RecordRules& rules, const Recordable& game) {
    ByteWriter out;
    out.text(kMark);
    out.text(rules.title);
    out.number(names_of_actions(rules.actions));
    out.number(std::bit_cast<std::uint64_t>(rules.step));
    game.write_start(out);
    return out.take();
}

}  // namespace

std::uint64_t names_of_actions(const ActionTable& actions) {
    ByteWriter all;
    for (const std::span<const ActionRow> rows : {std::span<const ActionRow>(kOwnRows), actions.rows()}) {
        for (const ActionRow& row : rows) {
            all.text(row.name);
        }
    }
    return checksum(all.view());
}

GameRecorder::GameRecorder(const std::filesystem::path& path, const RecordRules& rules, const Recordable& game) : game_(game), file_(path, head_of(rules, game)) {}

GameRecorder::~GameRecorder() {
    if (steps_ > 0) {
        quietly("the end of the recording", [&] { write_piece(nullptr); });
    }
}

void GameRecorder::before_step(const Actions& actions) {
    ++steps_;
    write_actions(second_, actions);
    game_.write_step(second_);
}

void GameRecorder::after_step() {
    if (steps_ == kStepsOfASecond) {
        const std::uint64_t fingerprint = game_.fingerprint();
        write_piece(&fingerprint);
    }
}

void GameRecorder::write_piece(const std::uint64_t* fingerprint) {
    ByteWriter piece;
    piece.number(std::exchange(steps_, 0));
    piece.bytes(std::exchange(second_, {}).view());
    if (fingerprint != nullptr) {
        piece.number(*fingerprint);
    }
    file_.add(piece.view());
}

RecordedGame read_recorded_game(const std::filesystem::path& path, const RecordRules& rules) {
    RecordedGame out{.start = {}, .recording = read_recording(path)};
    const auto refuse = [&](const std::string& why) { return std::runtime_error(std::format("{} {}", path.string(), why)); };
    ByteReader head(out.recording.head);
    if (head.text() != kMark) {
        throw refuse("was written by another version of the engine, or by a game that writes its own kind");
    }
    if (const std::string_view title = head.text(); title != rules.title) {
        throw refuse(std::format("is a recording of \"{}\", not of \"{}\"", title, rules.title));
    }
    if (head.number<std::uint64_t>() != names_of_actions(rules.actions)) {
        throw refuse(std::format("was written when \"{}\" had other actions. Only that version of the game can play it", rules.title));
    }
    if (std::bit_cast<double>(head.number<std::uint64_t>()) != rules.step) {
        throw refuse(std::format("was written when a step of \"{}\" had another length", rules.title));
    }
    const ByteView start = head.bytes(head.left());
    out.start.assign(start.begin(), start.end());
    return out;
}

Actions read_actions(ByteReader& in) {
    Actions out;
    for (float* const value : {&out.forward, &out.right, &out.turn_right, &out.turn_up}) {
        *value = std::bit_cast<float>(in.number<std::uint32_t>());
    }
    set_bits(out.held, in.number<std::uint64_t>());
    set_bits(out.pressed, in.number<std::uint64_t>());
    out.slot = in.signed_number();
    out.scroll = in.signed_number();
    return out;
}

}  // namespace engine
