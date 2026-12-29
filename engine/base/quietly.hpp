// For destructors. One that runs because something was thrown must not throw again, or the system ends the program there and
// then, and whatever else would still have been saved is lost.
#pragma once

#include <concepts>
#include <cstdio>
#include <exception>

namespace engine {

// Does it, and writes to the terminal what went wrong with it, instead of throwing. True if nothing did.
template <std::invocable Deed>
bool quietly(const char* what, Deed&& deed) noexcept {
    try {
        deed();
        return true;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s: %s\n", what, error.what());  // it asks for no memory, which may be just what is missing
    } catch (...) {
        std::fprintf(stderr, "%s: an error that says nothing about itself\n", what);
    }
    return false;
}

}  // namespace engine
