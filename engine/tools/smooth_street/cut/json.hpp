// Just enough JSON for the features of a GeoJSON file, one by one.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace street {

struct Json {
    enum class Sort : std::uint8_t { none, number, text, list, object } sort = Sort::none;
    double value = 0;  // true is 1
    std::string text;
    std::vector<Json> list;
    std::vector<std::string> keys;  // of an object: each names the one in `list` at its place
    const Json& operator[](std::string_view key) const;  // empty, if there is none
    double number(double otherwise = 0) const;           // also of a text that is one
};

// Calls `use` for each feature in the order of the file. Throws std::runtime_error if it is damaged.
void each_feature(std::string_view file, const std::function<void(const Json&)>& use);

}  // namespace street
