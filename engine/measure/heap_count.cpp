#include "engine/measure/heap_count.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <new>

#include "engine/measure/heap_hooks.hpp"
#include "engine/measure/heap_places.hpp"
#include "engine/measure/heap_refuse.hpp"

namespace engine::heap {

namespace {

// Threads write only their own, on a cache line of its own; the atomics are for those who read it meanwhile.
struct alignas(64) Counters {
    std::atomic<std::uint64_t> asked = 0, given_back = 0, bytes = 0;
    Count read() const { return {asked.load(std::memory_order_relaxed), given_back.load(std::memory_order_relaxed), bytes.load(std::memory_order_relaxed)}; }
};
// All of it is ready before the first constructor of the program runs, because those ask for memory too.
constinit std::array<Counters, kThreads> all_counters;
constinit std::atomic<std::size_t> threads_so_far = 0;
constinit thread_local Counters* own_counters = nullptr;

Counters& counters() {
    if (own_counters == nullptr) {
        own_counters = &all_counters[std::min(threads_so_far.fetch_add(1, std::memory_order_relaxed), kThreads - 1)];
    }
    return *own_counters;
}

void note_request(std::size_t bytes) {
    if (looks_away) {
        return;
    }
    Counters& own = counters();
    own.asked.fetch_add(1, std::memory_order_relaxed);
    own.bytes.fetch_add(bytes, std::memory_order_relaxed);
    if (recording != nullptr) {
        recording->note(bytes);
    }
}

void note_return() {
    if (!looks_away) {
        counters().given_back.fetch_add(1, std::memory_order_relaxed);
    }
}

}  // namespace

Count of_this_thread() { return counters().read(); }

std::vector<Count> of_all_threads() {
    std::vector<Count> all;
    {
        const LookAway mine;
        all.resize(std::min(threads_so_far.load(std::memory_order_relaxed), kThreads));
    }
    std::ranges::transform(all_counters.begin(), all_counters.begin() + static_cast<std::ptrdiff_t>(all.size()), all.begin(), &Counters::read);
    return all;
}

}  // namespace engine::heap

#if (defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)) && !defined(ENGINE_HEAP_REFUSES)

// A new of our own would hide the sanitizer's, which knows whether memory from new[] is given to delete, and with which size.
// So its heap calls us. GCC does not deliver the header <sanitizer/allocator_interface.h> that declares this.
extern "C" int __sanitizer_install_malloc_and_free_hooks(void (*malloc_hook)(const volatile void*, std::size_t), void (*free_hook)(const volatile void*));

namespace engine::heap {
[[maybe_unused]] static const int installed = __sanitizer_install_malloc_and_free_hooks([](const volatile void*, std::size_t bytes) { note_request(bytes); },
                                                                                 [](const volatile void* what) {
                                                                                     if (what != nullptr) {
                                                                                         note_return();
                                                                                     }
                                                                                 });
}

#else

namespace engine::heap {

#ifdef ENGINE_HEAP_REFUSES
static void refuse_if_wanted(std::size_t bytes) {
    std::size_t before = largest;
    while (bytes > before && !largest.compare_exchange_weak(before, bytes)) {
    }
    const bool counts_down = refuse_after >= 0;
    const bool refused = counts_down && refuse_after-- == 0;
    if (refused && stays_out) {
        none_left = true;
    }
    if (bytes > kTooMuch || refused || none_left) {
        throw std::bad_alloc();
    }
}
#else
static void refuse_if_wanted(std::size_t) {}
#endif

static void* ask(std::size_t bytes, std::size_t alignment) {
    refuse_if_wanted(bytes);
    note_request(bytes);
    bytes = std::max<std::size_t>(bytes, 1);
    while (true) {
        void* const got = alignment == 0 ? std::malloc(bytes) : std::aligned_alloc(alignment, (bytes + alignment - 1) / alignment * alignment);
        if (got != nullptr) {
            return got;
        }
        if (const std::new_handler handler = std::get_new_handler()) {
            handler();
        } else {
            throw std::bad_alloc();
        }
    }
}

static void give_back(void* what) {
    if (what != nullptr) {
        note_return();
        std::free(what);
    }
}

}  // namespace engine::heap

// All other forms, for arrays and without exceptions, call these: the standard says so.
void* operator new(std::size_t bytes) { return engine::heap::ask(bytes, 0); }
void* operator new(std::size_t bytes, std::align_val_t alignment) { return engine::heap::ask(bytes, static_cast<std::size_t>(alignment)); }
#ifdef ENGINE_HEAP_REFUSES
// Except beside a sanitizer, which has one of its own for each form; what that gave must not come back to us.
void* operator new(std::size_t bytes, const std::nothrow_t&) noexcept {
    try {
        return engine::heap::ask(bytes, 0);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}
#endif
void operator delete(void* what) noexcept { engine::heap::give_back(what); }
void operator delete(void* what, std::size_t) noexcept { engine::heap::give_back(what); }
void operator delete(void* what, std::align_val_t) noexcept { engine::heap::give_back(what); }
void operator delete(void* what, std::size_t, std::align_val_t) noexcept { engine::heap::give_back(what); }

#endif
