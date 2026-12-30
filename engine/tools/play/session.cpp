#include "engine/tools/play/session.hpp"

#include <algorithm>
#include <cstdio>
#include <format>
#include <iterator>
#include <print>
#include <stdexcept>
#include <utility>

#include "engine/adapter/replica_play.hpp"
#include "engine/base/log.hpp"
#include "engine/base/quietly.hpp"
#include "engine/base/timing.hpp"
#include "engine/tools/play/keys.hpp"
#include "engine/view/known_land.hpp"

namespace tools {

using namespace engine;

namespace {

Wishes wishes_of(const Actions& a, bool fly) {
    return {.forward = a.forward, .right = a.right, .turn_right = a.turn_right, .turn_up = a.turn_up, .jump = a.is_held(Action::jump) || a.was_pressed(Action::jump),
            .crouch = a.is_held(Action::crouch), .run = a.is_held(Action::sprint), .fly = fly,
            .strike = a.is_held(Action::attack) || a.was_pressed(Action::attack), .use = a.is_held(Action::use) || a.was_pressed(Action::use),
            .pick = a.is_held(Action::pick) || a.was_pressed(Action::pick), .slot = a.slot, .scroll = a.scroll};
}

}  // namespace

Session::Session(std::string name, const std::filesystem::path& folder, WorldSource& source, Painter& painter, Errands& errands, Jobs& jobs, const LoadRules& rules, std::span<const double> from, bool through_walls, std::size_t creatures,
                 const PlayerState* begin)
    : name_(std::move(name)), save_(folder.empty() ? nullptr : std::make_unique<WorldSave>(folder, kRegionEdge)), errands_(errands), jobs_(jobs), loader_(source, painter, errands, rules, save_.get()), light_(loader_, painter, errands),
      changes_(loader_, land_, jobs_), painter_(painter), creatures_(things_, jobs_), wanted_creatures_(creatures), through_walls_(through_walls), player_({}) {
    const Gaze start = Gaze::towards({from[0], from[1], from[2]}, {from[3], from[4], from[5]});
    PlayerState state{.feet = {from[0], from[1] - static_cast<double>(Pace{}.eyes), from[2]}, .yaw = start.yaw, .pitch = start.pitch};
    std::ranges::copy(replica::first_row(), state.row.begin());
    if (save_) {
        if (const std::optional<Bytes> kept = save_->kept(kPlayer)) {
            state = player_state_from(*kept).value_or(state);
        }
    }
    if (begin != nullptr) {
        state = *begin;
    }
    start_ = state;
    player_.put(state.feet);
    player_.turn({.turn_right = static_cast<float>(state.yaw), .turn_up = static_cast<float>(state.pitch)});
    flying_ = state.flying;
    hands_.slot = state.slot;
    for (std::size_t i = 0; i < kRow; ++i) {
        hands_.row[i] = state.row[i].empty() ? kUnknown : loader_.names().number(state.row[i]);
    }
    const Eye eye = player_.eye(share_);
    flight_.eye = eye.at;
    flight_.gaze = {static_cast<double>(eye.yaw), static_cast<double>(eye.pitch)};
}

void Session::frame(const Actions& actions, double seconds, bool paused) {
    if (through_walls_) {
        if (!paused) {
            const float rise = (actions.is_held(Action::jump) ? 1.0F : 0.0F) - (actions.is_held(Action::crouch) ? 1.0F : 0.0F);
            flight_.step(actions, rise, actions.is_held(Action::sprint), seconds);
        }
        loader_.update(flight_.eye, paused ? Vec3{} : flight_.velocity);
        light_.update(flight_.eye);
        return;
    }
    save_now_and_then(seconds);
    loader_.update(eye(), paused ? Vec3{} : player_.walker().body.velocity);
    light_.update(eye());
    land_.update(loader_);
    if (paused || ready()) {
        since_step_.restart();
    } else if (since_step_.seconds() > kLongestWait) {
        end_recording("the land here does not come; is the memory too small?");
    }
    if (!paused) {
        player_.turn(wishes_of(actions, flying_));
    }
}

void Session::step(const Actions& actions) {
    if (through_walls_) {
        return;
    }
    flying_ = flying_ != actions.was_pressed(Action::fly);
    Wishes wishes = wishes_of(actions, flying_);
    wishes.turn_right = wishes.turn_up = 0;  // done already
    player_.step(LandWithCreatures<LoadedLand>{land_, creatures_}, wishes);
    after_step(wishes);
    if (writer_) {
        // The wishes, not the keys: whoever has bound other keys since can still play it again.
        const Walker& walker = player_.walker();
        try {
            writer_->step({wishes, walker.yaw, walker.pitch}, [this] { return hash(); });
        } catch (const std::runtime_error& error) {
            end_recording(error.what());  // a full disk, say: no reason to end the game
        }
    }
}

void Session::save_now_and_then(double seconds) {
    if (!save_) {
        return;
    }
    keep_player();  // in every frame, so that a save holds the player and the world of the same moment
    if ((since_kept_ += seconds) > 1) {
        since_kept_ = 0;
        if (const std::size_t regions = loader_.state().regions; regions != seen_regions_) {  // only new land can bring new ones
            seen_regions_ = regions;
            misfits_ = save_->misfits().size();
        }
    }
    save_->update(seconds, errands_);
}

void Session::after_step(const Wishes& now) {
    const Walker& walker = player_.walker();
    {
        Ground ground(land_.cells(), land_.solids());
        creatures_.near(walker.body, kArm, near_);
        step_hands(ground, land_.hands(), hands_, walker, near_, now, {}, 1.0F / 60, deed_);
    }
    if (!deed_.empty()) {
        changes_.change(deed_);
    }
    changes_.end_step();
    const bool all_here = creatures_.size() >= wanted_creatures_;
    const Stopwatch watch;
    for (int i = 0; i < kNewInAStep && creatures_.size() < wanted_creatures_; ++i) {
        creatures_.settle(land_.cells(), land_.solids(), walker.body, 6, wanted_creatures_ > 50 ? 120 : 20);
    }
    creatures_.step(land_.cells(), land_.solids(), walker.body);
    if (all_here) {
        creature_steps_.note(watch.milliseconds());
    }
}

void Session::record(const std::filesystem::path& file, std::vector<LandFile> land) {
    check_repeatable(loader_);
    writer_ = std::make_unique<GameWriter>(file, GameStart{start_, std::move(land), static_cast<std::uint32_t>(wanted_creatures_)});
    thrown_away_ = true;
}

bool Session::repeat(const PlayedStep& step) {
    loader_.update(player_.eye().at, player_.walker().body.velocity);
    land_.update(loader_);
    if (!knows_land()) {
        return false;
    }
    player_.repeat(LandWithCreatures<LoadedLand>{land_, creatures_}, step.wishes, step.yaw, step.pitch);
    after_step(step.wishes);
    return true;
}

std::uint64_t Session::hash() {
    return hash_of(player_.walker(), hands_, changes_.fingerprint(), creatures_.fingerprint(), [this](CellId id) { return loader_.names().name(id); });
}

bool Session::knows_land() const { return is_known(loader_, player_.walker().eye().at, (wanted_creatures_ > 0 ? creatures_.farthest() : 0) + kSurelyKnown); }

void Session::end_recording(const std::string& why) {
    writer_.reset();
    problems_.push_back("The recording has ended: " + why);
    log_warning("recording", "{}", problems_.back());
}

std::string Session::save() {
    if (!save_) {
        return {};
    }
    keep_player();
    return save_->save();
}

std::vector<std::string> Session::take_problems() {
    std::vector<std::string> out = std::exchange(problems_, {});
    for (const std::vector<std::string>& all = loader_.state().problems; told_ < all.size(); ++told_) {
        log_warning("world", "{}", all[told_]);
        out.push_back(all[told_]);
    }
    if (!save_) {
        return out;
    }
    std::ranges::move(save_->take_problems(), std::back_inserter(out));
    if (misfits_ > told_misfits_) {  // the regions were made anew from another map since
        told_misfits_ = misfits_;
        out.push_back(std::format("The land has changed: {} of your changes do not fit there now. They are kept", misfits_));
    }
    return out;
}

const std::array<std::string, kRow>& Session::row() {
    for (std::size_t i = 0; i < kRow; ++i) {
        if (named_[i] != hands_.row[i]) {
            named_[i] = hands_.row[i];
            names_[i] = named_[i] == kUnknown ? std::string() : loader_.names().name(named_[i]);
        }
    }
    return names_;
}

std::optional<BoxEdges> Session::looked_at() const {
    if (through_walls_ || !hands_.seen) {
        return std::nullopt;
    }
    const Outline outline = outline_of(land_.solids(), *hands_.seen);
    return BoxEdges{outline.low, outline.high};
}

void Session::draw_body(DebugLines& lines) {
    if (through_walls_) {
        return;
    }
    Ground ground(land_.cells(), land_.solids());
    const Span3 body = player_.walker().body.box();
    touched_by(ground, body, touched_);
    for (const Span3& box : touched_) {
        lines.box(place_of(box.low), place_of(box.high), {255, 60, 40}, true);
    }
    lines.box(place_of(body.low), place_of(body.high), {255, 255, 255}, true);
    if (hands_.seen) {
        const Outline outline = outline_of(land_.solids(), *hands_.seen);
        const auto middle = [](double low, double high) { return (low + high) / 2; };
        lines.cross({middle(outline.low.x, outline.high.x), middle(outline.low.y, outline.high.y), middle(outline.low.z, outline.high.z)}, 0.5, {255, 230, 60}, true);
    }
}

std::string Session::name_of_cell(Int3 cell) {
    const CellId id = CellReader(land_.cells()).at(cell);
    return id == kUnknown ? "nothing loaded" : loader_.names().name(id);
}

void Session::show_creatures(const Camera& camera, std::vector<DrawItem>& items, std::vector<DrawItem>& throwing) {
    if (!figures_) {
        const CellId kind = loader_.names().number(std::string(replica::creature_look()));
        if (const LookTable* const looks = loader_.looks_of(kind)) {
            figures_.emplace(painter_, *looks, kind, standing_figure());
        }
    }
    if (figures_) {
        figures_->add<Head>(things_, camera, static_cast<float>(share_), 200, items, &throwing);
    }
}

Gaze Session::gaze() const {
    if (through_walls_) {
        return flight_.gaze;
    }
    const Eye eye = player_.eye(share_);
    return {static_cast<double>(eye.yaw), static_cast<double>(eye.pitch)};
}

void Session::keep_player() {
    PlayerState state{.feet = feet(), .yaw = gaze().yaw, .pitch = gaze().pitch, .flying = flying_, .slot = hands_.slot};
    for (std::size_t i = 0; i < kRow; ++i) {
        state.row[i] = hands_.row[i] == kUnknown ? std::string() : loader_.names().name(hands_.row[i]);
    }
    save_->keep(kPlayer, to_bytes(state));
}

SaveInTrouble::~SaveInTrouble() {
    if (std::uncaught_exceptions() == before_ || !session_ || !session_->is_saved()) {
        return;
    }
    quietly("saving", [&] {
        const std::string problem = session_->save();
        std::println(stderr, "{}", problem.empty() ? "The world is saved." : problem);
    });
}

}  // namespace tools
