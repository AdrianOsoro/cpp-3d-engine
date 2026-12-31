// For destructors. One that runs because something was thrown must not throw again, or the system ends the program there and
// then, and whatever else would still have been saved is lost.
#pragma once

#include <concepts>
#include <exception>

#include "engine/base/log.hpp"

namespace engine {

// Does it, and tells the log what went wrong with it, instead of throwing. True if nothing did.
template <std::invocable Deed>
// NOLINTNEXTLINE(bugprone-exception-escape): the log throws nothing, see log_faults_test, but the checker follows std::format into it
bool quietly(const char* what, Deed&& deed) noexcept {
    try {
        deed();
        return true;
    } catch (const std::exception& error) {
        log_error("program", "{}: {}", what, error.what());  // it asks for no memory, which may be just what is missing
    } catch (...) {
        log_error("program", "{}: an error that says nothing about itself", what);
    }
    return false;
}

}  // namespace engine
