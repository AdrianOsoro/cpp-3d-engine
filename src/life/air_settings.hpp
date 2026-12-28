#pragma once

#include <string>

#include "life/atmosphere.hpp"

// Reads "name value" lines; # begins a comment. Throws std::runtime_error, with the line, if something is wrong.
AirSettings read_air_settings(const std::string& path);
