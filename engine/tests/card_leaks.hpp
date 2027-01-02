// For tests that open the graphics card and are watched for lost memory. The driver loses a little of its own when it is opened;
// leaks.supp forgives that by the name of its library. The report is made at the very end, when the driver is gone and its
// name with it, so here it is kept until then.
#pragma once

#include <dlfcn.h>
#include <link.h>

#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace engine {

inline void keep_driver_loaded() {
    std::vector<std::string> names;
    dl_iterate_phdr(
        [](dl_phdr_info* library, std::size_t, void* to) {
            if (std::string_view(library->dlpi_name).contains("libvulkan_")) {
                static_cast<std::vector<std::string>*>(to)->emplace_back(library->dlpi_name);
            }
            return 0;
        },
        &names);
    for (const std::string& name : names) {
        dlopen(name.c_str(), RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
    }
}

// Before the card is opened for the first time, in tests that open it more than about a thousand times. Mesa's driver for Android's emulator (gfxstream),
// which Fedora installs with the others, takes one of the 1024 keys for data of a thread each time and never gives it back, whichever card is then used.
// After that libusb gets none when SDL looks for gamepads, and ends the program. A game opens the card once.
// The driver that draws without a card (lvp) stays out too: the engine refuses it anyway, and alone it is gone before keep_driver_loaded() can keep its name.
inline void leave_out_driver_that_takes_keys() { setenv("VK_LOADER_DRIVERS_DISABLE", "*gfxstream*,*lvp*", 0); }

// Loses memory of our own, to see that this is still noticed.
[[gnu::noinline]] inline void forget_on_purpose() {
    [[maybe_unused]] static int* volatile lost = nullptr;
    lost = new int[25];
    lost = nullptr;
}

}  // namespace engine
