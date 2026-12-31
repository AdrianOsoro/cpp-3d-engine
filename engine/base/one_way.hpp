// A queue from exactly one thread to exactly one other. Neither ever waits: if it is full or empty, that is the answer. For threads that may not be held up,
// such as the one that makes sound.
//
// Each side moves only its own mark. Whoever has written tells it with `release`, whoever looks asks with `acquire`: so what was written is seen before the
// mark that says it is there. The marks lie 64 bytes apart, or the two processors would take one cache line from each other all the time.
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <span>
#include <type_traits>
#include <vector>

#include "engine/base/must.hpp"

namespace engine {

template <typename T>
    requires std::is_trivially_copyable_v<T>
class OneWay {
public:
    explicit OneWay(std::size_t room) : places_(room) { ENGINE_MUST(room > 0 && (room & (room - 1)) == 0); }  // a power of two

    // How many of them went in, or came out: the first ones.
    std::size_t push(std::span<const T> all) {
        const std::size_t at = written_.load(std::memory_order_relaxed), many = std::min(all.size(), places_.size() - (at - read_.load(std::memory_order_acquire)));
        for (std::size_t i = 0; i < many; ++i) {
            places_[(at + i) & (places_.size() - 1)] = all[i];
        }
        written_.store(at + many, std::memory_order_release);
        return many;
    }
    std::size_t pop(std::span<T> out) {
        const std::size_t at = read_.load(std::memory_order_relaxed), many = std::min(out.size(), written_.load(std::memory_order_acquire) - at);
        for (std::size_t i = 0; i < many; ++i) {
            out[i] = places_[(at + i) & (places_.size() - 1)];
        }
        read_.store(at + many, std::memory_order_release);
        return many;
    }
    bool push(const T& one) { return push(std::span(&one, 1)) == 1; }
    bool pop(T& one) { return pop(std::span(&one, 1)) == 1; }
    std::size_t waiting() const { return written_.load(std::memory_order_acquire) - read_.load(std::memory_order_acquire); }  // for either of the two
    std::size_t room() const { return places_.size(); }

private:
    std::vector<T> places_;
    alignas(64) std::atomic<std::size_t> written_ = 0;
    alignas(64) std::atomic<std::size_t> read_ = 0;
};
static_assert(std::atomic<std::size_t>::is_always_lock_free);

}  // namespace engine
