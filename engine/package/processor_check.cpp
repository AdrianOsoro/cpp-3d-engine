// Only in the build for others (preset "package"): on a processor that is too old, says so and ends, where the program would
// otherwise die of an illegal instruction without a word.
// It runs before everything else in the program, even before the libraries set themselves up, and CMake compiles this one file
// for every x86-64 processor. So it uses nothing from the standard library: a function shared with another file could be that
// file's version, with the very instructions that are missing.
#include <unistd.h>

namespace {

constexpr char kTooOld[] =
    "Sorry, this computer's processor is too old for this game. It needs AVX2 and what came with it, which Intel's Core\n"
    "processors have since 2013 and AMD's since 2015 (some cheap ones got it later). Nothing is broken.\n";

void check_processor() {
    __builtin_cpu_init();
    if (!__builtin_cpu_supports("x86-64-v3")) {  // also asks whether the system lets programs use the wide registers
        [[maybe_unused]] const ssize_t written = ::write(STDERR_FILENO, kTooOld, sizeof kTooOld - 1);
        ::_exit(3);
    }
}

[[gnu::section(".preinit_array"), gnu::used]] void (*first_of_all)() = check_processor;

}  // namespace
