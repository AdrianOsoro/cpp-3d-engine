#include "engine/measure/heap_places.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "engine/measure/heap_hooks.hpp"
#include "engine/measure/symbols.hpp"

namespace engine::heap {

namespace {

// Position after the bracket that closes the one at `from`.
std::size_t after_bracket(std::string_view text, std::size_t from) {
    int depth = 0;
    for (std::size_t i = from; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '(' || c == '<' || c == '{' || c == '[') {
            ++depth;
        } else if ((c == ')' || c == '}' || c == ']' || (c == '>' && text[i - 1] != '-')) && --depth == 0) {
            return i + 1;
        }
    }
    return text.size();
}

bool is_strange(std::string_view name) {
    return name.empty() || name.starts_with("std::") || name.starts_with("__") || name.starts_with("operator new") || name.starts_with("engine::heap::") ||
           name.starts_with("[libasan") || name.starts_with("[libtsan") || name.starts_with("[libstdc++") || name.starts_with("[libc.so") || name == "_start";
}

}  // namespace

std::string name_only(std::string_view function) {
    constexpr std::string_view kNameless = "(anonymous namespace)", kCall = "operator()";
    std::string out;
    for (std::size_t i = 0; i < function.size();) {
        const std::string_view rest = function.substr(i);
        if (rest.starts_with(kNameless)) {
            out += kNameless;
            i += kNameless.size();
        } else if (rest.starts_with(kCall)) {
            out += kCall;
            i += kCall.size();
        } else if (rest.starts_with("operator new") || rest.starts_with("operator delete")) {
            return std::string(rest.substr(0, rest.find('(')));
        } else if (rest.starts_with("{lambda")) {
            out += "{lambda}";
            i = after_bracket(function, i);
        } else if (rest[0] == '<' || rest.starts_with("[abi:")) {
            i = after_bracket(function, i);
        } else if (rest[0] == '(') {
            // The arguments: the name ends here, unless something within that function follows.
            i = after_bracket(function, i);
            if (function.substr(i).starts_with(" const::")) {
                i += std::string_view(" const").size();
            }
            if (!function.substr(i).starts_with("::")) {
                return out;
            }
        } else if (rest[0] == ' ') {
            out.clear();  // that was the type it returns
            ++i;
        } else {
            out += rest[0];
            ++i;
        }
    }
    return out;
}

Record::Record() {
    if (recording != nullptr) {
        throw std::logic_error("this thread is being recorded already");
    }
    const LookAway mine;
    // The first walk up the stack loads what it needs for that.
    static_cast<void>(std::stacktrace::current());
    recording = this;
}

Record::~Record() {
    recording = nullptr;
    const LookAway mine;
    std::exchange(requests_, {});
}

void Record::note(std::size_t bytes) {
    if (paused_) {
        return;
    }
    const LookAway mine;
    std::stacktrace stack = std::stacktrace::current(1);
    const auto same = std::ranges::find(requests_, stack, &Request::stack);
    Request& request = same != requests_.end() ? *same : requests_.emplace_back(std::move(stack));
    ++request.asked;
    request.bytes += bytes;
}

std::vector<Place> Record::places(std::size_t callers) const {
    const LookAway mine;
    const Symbols symbols;
    std::vector<Place> places;
    for (const Request& request : requests_) {
        std::vector<std::string> functions;
        for (const std::stacktrace_entry& entry : request.stack) {
            if (std::string name = name_only(symbols.name_at(entry.native_handle())); !is_strange(name) && (functions.empty() || functions.back() != name)) {
                functions.push_back(std::move(name));
                if (functions.size() > callers) {
                    break;
                }
            }
        }
        const auto same = std::ranges::find(places, functions, &Place::functions);
        Place& place = same != places.end() ? *same : places.emplace_back(std::move(functions));
        place.asked += request.asked;
        place.bytes += request.bytes;
    }
    std::ranges::stable_sort(places, std::ranges::greater{}, &Place::asked);
    return places;
}

}  // namespace engine::heap
