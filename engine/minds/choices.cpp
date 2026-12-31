#include "engine/minds/choices.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <stdexcept>

namespace engine {

namespace {

constexpr float kKeepsOn = 1.1F;

[[noreturn]] void wrong(int line, std::string_view what) { throw std::runtime_error(std::format("choices, line {}: {}", line, what)); }

// The next word of the line, which it loses; empty at the end.
std::string_view next_word(std::string_view& line) {
    constexpr std::string_view kBetween = " \t\r";
    line.remove_prefix(std::min(line.find_first_not_of(kBetween), line.size()));
    const std::string_view word = line.substr(0, line.find_first_of(kBetween));
    line.remove_prefix(word.size());
    return word;
}

float number(std::string_view& line, int at) {
    const std::string_view word = next_word(line);
    float value = 0;
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (error != std::errc{} || end != word.data() + word.size() || !std::isfinite(value)) {
        wrong(at, std::format("'{}' is no number", word));
    }
    return value;
}

}  // namespace

Choices::Choices(std::string_view text, std::span<const std::string_view> inputs) {
    for (int at = 1; !text.empty(); ++at) {
        std::string_view line = text.substr(0, text.find('\n'));
        text.remove_prefix(std::min(line.size() + 1, text.size()));
        line = line.substr(0, line.find('#'));
        const bool is_indented = !line.empty() && (line.front() == ' ' || line.front() == '\t');
        const std::string_view word = next_word(line);
        if (word.empty()) {
            continue;
        }
        if (!is_indented) {
            if (std::ranges::any_of(choices_, [&](const Choice& one) { return one.name == word; })) {
                wrong(at, std::format("there is '{}' already", word));
            }
            const auto end = static_cast<std::uint32_t>(whens_.size());
            choices_.push_back({.name = std::string(word), .first = end, .end = end});
        } else if (choices_.empty()) {
            wrong(at, "this belongs to no choice");
        } else if (word == "score") {
            choices_.back().score = number(line, at);
        } else if (word == "stays") {
            choices_.back().stays = number(line, at);
        } else if (word == "when") {
            const std::string_view name = next_word(line);
            const auto input = std::ranges::find(inputs, name);
            if (input == inputs.end()) {
                wrong(at, std::format("nobody knows '{}'", name));
            }
            const float from = number(line, at);
            if (next_word(line) != "to") {
                wrong(at, "it has to be: when NAME NUMBER to NUMBER");
            }
            const float to = number(line, at);
            if (from == to) {
                wrong(at, "the two numbers must differ");
            }
            whens_.push_back({static_cast<std::uint32_t>(input - inputs.begin()), from, to});
            choices_.back().end = static_cast<std::uint32_t>(whens_.size());
        } else {
            wrong(at, std::format("nobody knows '{}'", word));
        }
        if (!next_word(line).empty()) {
            wrong(at, "there is something left at the end");
        }
    }
    if (choices_.empty()) {
        throw std::runtime_error("choices: there are none");
    }
}

float Choices::score(std::uint32_t choice, std::span<const float> inputs) const {
    const Choice& one = choices_[choice];
    float score = one.score;
    for (std::uint32_t i = one.first; i < one.end; ++i) {
        const When& when = whens_[i];
        score *= std::clamp((inputs[when.input] - when.from) / (when.to - when.from), 0.0F, 1.0F);
    }
    return score;
}

Decision Choices::decide(std::span<const float> inputs, const Decision& now, float seconds) const {
    Decision best{.choice = now.choice, .score = score(now.choice, inputs), .since = now.since + seconds};
    if (now.since < choices_[now.choice].stays) {
        return best;
    }
    float most = best.score * kKeepsOn;
    for (std::uint32_t i = 0; i < choices_.size(); ++i) {
        if (const float is = score(i, inputs); i != now.choice && is > most) {
            most = is;
            best = {.choice = i, .score = is, .since = 0};
        }
    }
    return best;
}

std::uint32_t Choices::find(std::string_view name) const {
    const auto it = std::ranges::find(choices_, name, &Choice::name);
    if (it == choices_.end()) {
        throw std::runtime_error(std::format("choices: there is no '{}'", name));
    }
    return static_cast<std::uint32_t>(it - choices_.begin());
}

}  // namespace engine
