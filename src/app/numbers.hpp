// Numbers typed by a person: all of the text must be one, and within bounds, or the message says what is wrong.
#pragma once

#include <charconv>
#include <cmath>
#include <concepts>
#include <format>
#include <stdexcept>
#include <string_view>
#include <vector>

template <typename Number>
Number read_number(std::string_view what, std::string_view text, Number lowest, Number highest) {
    Number value{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if constexpr (std::floating_point<Number>) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument(std::format("{} must be a number, not {}", what, text));
        }
    }
    if (error != std::errc{} || end != text.data() + text.size() || value < lowest || value > highest) {
        throw std::invalid_argument(std::format("{} must be a number from {} to {}, not {}", what, lowest, highest, text));
    }
    return value;
}

// Separated by commas.
template <typename Number>
std::vector<Number> read_numbers(std::string_view what, std::string_view text, std::size_t count, Number lowest, Number highest) {
    std::vector<Number> out;
    while (true) {
        const auto comma = text.find(',');
        out.push_back(read_number(what, text.substr(0, comma), lowest, highest));
        if (comma == text.npos) {
            break;
        }
        text.remove_prefix(comma + 1);
    }
    if (count != 0 && out.size() != count) {
        throw std::invalid_argument(std::format("{} needs {} numbers with commas between them, not {}", what, count, out.size()));
    }
    return out;
}
