// Vulkan's own checks (the validation layer). They read every call before the driver does and write to the output what is wrong.
#pragma once

namespace engine {

// In a debug build: makes them known to Vulkan, before the card is opened, and says so if there are none. True if the card
// should be opened carefully. In a release build it does nothing and is false.
bool find_checks();

}  // namespace engine
