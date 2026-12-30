// Things that others know only by a number. A number that was given back is never valid again, even when another thing has
// taken the place: it holds the place and how many things have been there. So an old number finds nothing instead of a stranger.
#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace engine {

// Handle: an enum class of 32 bits. Handle{} is never given out, so it can stand for "none".
template <typename Handle, typename Thing>
class Handles {
public:
    static constexpr std::uint32_t kPlaceBits = 20, kPlaces = 1U << kPlaceBits;  // a million at a time
    static constexpr std::uint32_t kTurns = 1U << (32 - kPlaceBits);             // and 4,095 one after another in each place

    Handle add(Thing thing) {
        if (free_.empty()) {
            if (slots_.size() == kPlaces) {
                throw std::length_error("more things than there are handles");
            }
            slots_.push_back({});
            free_.push_back(static_cast<std::uint32_t>(slots_.size() - 1));
        }
        const std::uint32_t place = free_.back();
        slots_[place].thing = std::move(thing);
        slots_[place].used = true;
        free_.pop_back();
        return static_cast<Handle>(slots_[place].turn << kPlaceBits | place);
    }
    // Nothing if it was given back or never given out. Valid until the next add().
    const Thing* find(Handle handle) const {
        const auto number = static_cast<std::uint32_t>(handle);
        const std::uint32_t place = number % kPlaces;
        const bool valid = place < slots_.size() && slots_[place].used && slots_[place].turn == number >> kPlaceBits;
        return valid ? &slots_[place].thing : nullptr;
    }
    Thing* find(Handle handle) { return const_cast<Thing*>(std::as_const(*this).find(handle)); }
    bool remove(Handle handle) {  // false if there was no such thing
        if (find(handle) == nullptr) {
            return false;
        }
        const std::uint32_t place = static_cast<std::uint32_t>(handle) % kPlaces;
        Slot& slot = slots_[place];
        slot.thing = Thing{};
        slot.used = false;
        // After its last turn a place stays empty for ever, or its first handles would be valid again.
        if (++slot.turn < kTurns) {
            free_.push_back(place);
        }
        return true;
    }

private:
    struct Slot {
        Thing thing{};
        std::uint32_t turn = 1;
        bool used = false;
    };
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
};

}  // namespace engine
