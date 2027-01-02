// Keeps to the memory allowed: less detail when it is full, more when there is room again.
#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/view/world_loader_parts.hpp"

namespace engine {

namespace {

constexpr std::uint64_t kFirstGrowth = 120, kLongestGrowth = 7200;  // frames, see WorldLoader::grow_after_
constexpr double kOtherPlace = 64;                                  // metres; from here on the memory may suffice again

}  // namespace

bool WorldLoader::make_room(std::size_t bytes) {
    if (state_.memory + bytes <= limit()) {
        state_.memory += bytes;
        state_.most_memory = std::max(state_.most_memory, state_.memory);
        return true;
    }
    squeeze();
    return false;
}

// To read or mesh again what was refused, only to find again that there is no room for it, would be work for nothing. So its
// size is remembered, and it is asked for once that much is free. Until then there has to be less detail.
bool WorldLoader::may_fit(std::size_t bytes) {
    if (bytes == 0 || state_.memory + bytes <= limit()) {
        return true;
    }
    squeeze();
    return false;
}

void WorldLoader::squeeze() {
    if (state_.detail > LoadState::kLeastDetail && frame_ - squeezed_in_ > 10) {  // the last step needs a moment to show
        state_.detail = std::max(LoadState::kLeastDetail, state_.detail * 0.9);
        squeezed_in_ = frame_;
        changed_ = true;
        squeezed_at_ = eyes_[0];
        if (std::exchange(grew_, false)) {
            grow_after_ = std::clamp(grow_after_ * 2, kFirstGrowth, kLongestGrowth);
        }
    }
}

void WorldLoader::painter_is_full(const NoRoom& full) {
    full_at_ = state_.memory;
    try_more_ = frame_ + kTryAgain;
    tell_once(full.what());
}

// The way back from squeeze(): a little more detail from time to time, for as long as it fits.
void WorldLoader::try_for_more(Place eye) {
    if (full_at_ < rules_.memory && frame_ >= try_more_) {  // there may be room again by now
        full_at_ += rules_.memory / 20;
        try_more_ = frame_ + kTryAgain;
        grow_after_ = 0;
    }
    if (std::hypot(eye.x - squeezed_at_.x, eye.z - squeezed_at_.z) > kOtherPlace) {
        grow_after_ = 0;
        squeezed_at_ = eye;
    }
    if (state_.detail < 1 && state_.memory < limit() / 10 * 7 && frame_ - squeezed_in_ > std::max(grow_after_, kFirstGrowth)) {
        grew_ = true;
        state_.detail = std::min(1.0, state_.detail * 1.1);
        squeezed_in_ = frame_;
        changed_ = true;
    }
}

void WorldLoader::drop(Column& column) {
    mesh_changes_ += column.pieces.empty() ? 0 : 1;
    tree_is_old_ = tree_is_old_ || column.ready;
    for (const Piece& piece : column.pieces) {
        painter_.forget(piece.mesh);
    }
    state_.memory -= column.bytes;
    column.pieces.clear();
    column.bytes = 0;
    column.ready = false;
}

}  // namespace engine
