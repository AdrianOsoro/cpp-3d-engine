#include "engine/hands/played_game.hpp"

#include <bit>
#include <stdexcept>

namespace engine {

namespace {

void put(ByteWriter& out, float value) { out.number(std::bit_cast<std::uint32_t>(value)); }
float take_float(ByteReader& in) { return std::bit_cast<float>(in.number<std::uint32_t>()); }

enum : std::uint8_t { kJump = 1, kCrouch = 2, kRun = 4, kFly = 8, kStrike = 16, kUse = 32, kPick = 64 };

void put(ByteWriter& out, const PlayedStep& step) {
    const Wishes& w = step.wishes;
    put(out, w.forward);
    put(out, w.right);
    put(out, step.yaw);
    put(out, step.pitch);
    const auto bit = [](bool on, int which) { return on ? which : 0; };
    out.number(static_cast<std::uint8_t>(bit(w.jump, kJump) | bit(w.crouch, kCrouch) | bit(w.run, kRun) | bit(w.fly, kFly) | bit(w.strike, kStrike) | bit(w.use, kUse) | bit(w.pick, kPick)));
    out.signed_number(w.slot);
    out.signed_number(w.scroll);
}
PlayedStep take_step(ByteReader& in) {
    PlayedStep out;
    out.wishes.forward = take_float(in);
    out.wishes.right = take_float(in);
    out.yaw = take_float(in);
    out.pitch = take_float(in);
    const auto held = in.number<std::uint8_t>();
    out.wishes.jump = held & kJump;
    out.wishes.crouch = held & kCrouch;
    out.wishes.run = held & kRun;
    out.wishes.fly = held & kFly;
    out.wishes.strike = held & kStrike;
    out.wishes.use = held & kUse;
    out.wishes.pick = held & kPick;
    out.wishes.slot = in.signed_number();
    out.wishes.scroll = in.signed_number();
    return out;
}

Bytes head_of(const GameStart& start) {
    ByteWriter out;
    const Bytes player = to_bytes(start.player);
    out.number(static_cast<std::uint32_t>(player.size()));
    out.bytes(player);
    out.number(static_cast<std::uint32_t>(start.land.size()));
    for (const LandFile& file : start.land) {
        out.text(file.name);
        out.number(file.sum);
    }
    return out.take();
}

}  // namespace

std::uint64_t hash_of(const Walker& walker, const Hands& hands, std::uint64_t changes, const std::function<std::string(CellId)>& name_of) {
    ByteWriter all;
    const Body& body = walker.body;
    for (const auto part : body.at) {
        all.number(static_cast<std::uint64_t>(part));
    }
    for (const float part : {body.velocity.x, body.velocity.y, body.velocity.z, body.weight, walker.yaw, walker.pitch, walker.eyes, walker.eyes_behind}) {
        put(all, part);
    }
    for (const std::int32_t part : {body.height, body.half_width, body.step, body.stepped}) {
        all.signed_number(part);
    }
    for (const bool part : {body.on_ground, body.blocked, body.in_a_wall, body.steered, body.keeps_to_edges, walker.crouching}) {
        all.number(static_cast<std::uint8_t>(part));
    }
    for (const CellId id : hands.row) {
        all.text(id == kUnknown ? std::string() : name_of(id));
    }
    const HandNumbers numbers = numbers_of(hands);
    for (std::size_t i = kRow; i < numbers.size(); ++i) {
        all.number(numbers[i]);
    }
    all.number(changes);
    return checksum(all.view());
}

GameWriter::GameWriter(const std::filesystem::path& path, const GameStart& start) : file_(path, head_of(start)) {}

void GameWriter::step(const PlayedStep& done, const std::function<std::uint64_t()>& hash) {
    put(piece_, done);
    if (++steps_ % kStepsOfAPiece == 0) {
        piece_.number(hash());
        file_.add(piece_.view());
        piece_ = {};
    }
}

PlayedGame read_game(const std::filesystem::path& path) {
    const Recording file = read_recording(path);
    PlayedGame out;
    out.problem = file.problem;
    ByteReader head(file.head);
    const auto player = player_state_from(head.bytes(head.number<std::uint32_t>()));
    if (!player) {
        throw std::runtime_error(path.string() + ": where the player began cannot be read");
    }
    out.start.player = *player;
    for (auto left = head.number<std::uint32_t>(); left > 0; --left) {
        std::string name(head.text());
        out.start.land.push_back({std::move(name), head.number<std::uint64_t>()});
    }
    for (const Bytes& piece : file.pieces) {
        ByteReader in(piece);
        for (std::size_t i = 0; i < kStepsOfAPiece; ++i) {
            out.steps.push_back(take_step(in));
        }
        out.hashes.push_back(in.number<std::uint64_t>());
    }
    return out;
}

bool GameCheck::step(const std::function<std::uint64_t()>& hash) {
    if (++steps_ % kStepsOfAPiece != 0) {
        return true;
    }
    const std::size_t piece = steps_ / kStepsOfAPiece - 1;
    return piece >= game_.hashes.size() || game_.hashes[piece] == hash();
}

}  // namespace engine
