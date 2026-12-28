// The command that keeps the world alive while it runs.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

// Returns the program's exit code. Throws std::invalid_argument for options it does not know.
int run_live(std::uint64_t seed, std::span<const std::string_view> options);
