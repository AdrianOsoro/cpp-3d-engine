// Large blocks of memory lie in large pages. Linux gives memory in pages of 4 KB, each when it is first touched, and clears it: half of the time in which a
// big car was converted went there, in 290,000 pieces. Of 2 MB each there are 500 times fewer, and the processor finds its way through them faster too.
//
// Linux does so only where it is asked to ("madvise" in /sys/kernel/mm/transparent_hugepage/enabled, as Fedora and Ubuntu have it), so this asks. A block
// takes no more memory for it: only pages that lie wholly within it are large. It is the usual `new` in every other way. Whoever brings a `new` of their own, as engine/measure does, has theirs: then the linker leaves this one in the library.
#if defined(__linux__) && !defined(__SANITIZE_ADDRESS__) && !defined(__SANITIZE_THREAD__)  // those watch over a heap of their own
#include <sys/mman.h>

#include <cstddef>
#include <cstdlib>
#include <new>

namespace {

constexpr std::size_t kLargePage = std::size_t{2} << 20;
constexpr std::size_t kLarge = 2 * kLargePage;  // from here on. At least half of such a block lies in large pages

void* ask(std::size_t bytes) noexcept {
    if (bytes < kLarge) {
        return std::malloc(bytes);
    }
    void* const block = std::aligned_alloc(kLargePage, bytes);
    if (block != nullptr) {
        ::madvise(block, bytes / kLargePage * kLargePage, MADV_HUGEPAGE);  // if it cannot be, the pages are small ones
    }
    return block;
}

}  // namespace

void* operator new(std::size_t bytes) {
    while (true) {
        if (void* const block = ask(bytes)) {
            return block;
        }
        const std::new_handler make_room = std::get_new_handler();
        if (make_room == nullptr) {
            throw std::bad_alloc();
        }
        make_room();
    }
}
void operator delete(void* block) noexcept { std::free(block); }
void operator delete(void* block, std::size_t) noexcept { std::free(block); }
#endif
