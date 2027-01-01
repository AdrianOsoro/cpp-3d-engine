#include "engine/things/prefab_read.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>
#include <utility>

#include "engine/things/family.hpp"

namespace engine {

namespace {

constexpr std::string_view kSpace = " \t\r";

// Takes the first word off, "" at the end.
std::string_view next_word(std::string_view& text) {
    text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
    const std::string_view word = text.substr(0, text.find_first_of(kSpace));
    text.remove_prefix(word.size());
    return word;
}
bool is_name(std::string_view word) {
    return !word.empty() && std::ranges::all_of(word, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '/'; });
}

}  // namespace

void Prefabs::Reader::wrong(std::string_view why) const {
    throw std::invalid_argument(changes_ ? std::format("change {} of {}: {}", line_, prefab_->name, why) : std::format("line {}: {}", line_, why));
}

std::vector<Prefabs::Prefab> Prefabs::Reader::read(std::string_view text) && {
    while (!text.empty()) {
        ++line_;
        const std::string_view one = text.substr(0, text.find('\n'));
        text.remove_prefix(std::min(one.size() + 1, text.size()));
        line(one.substr(0, one.find('#')));
    }
    end_prefab();
    return std::move(all_);
}

void Prefabs::Reader::change(Prefab& prefab, std::string_view text) {
    prefab_ = &prefab, changes_ = true;
    while (!text.empty()) {
        ++line_;
        // A ; also stands between values in a row. There it has no space after it.
        std::size_t end = 0;
        while (end < text.size() && text[end] != '\n' && !(text[end] == ';' && (end + 1 == text.size() || kSpace.contains(text[end + 1])))) {
            ++end;
        }
        line(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    end_prefab();
}

void Prefabs::Reader::line(std::string_view text) {
    const std::string_view first = next_word(text);
    if (first.empty()) {
        return;
    }
    if (first == "prefab") {
        begin_prefab(text);
    } else if (prefab_ == nullptr) {
        wrong(std::format("\"{}\" belongs to no prefab: the first line has to be prefab and a name", first));
    } else if (first == "part") {
        begin_part(text);
    } else if (first == "without") {
        without(text);
    } else if (const Description* const what = kinds_.find(first)) {
        data(*what, text);
    } else {
        wrong(std::format("there is no kind of data called \"{}\"", first));
    }
}

void Prefabs::Reader::begin_prefab(std::string_view words) {
    if (changes_) {
        wrong("a change is no prefab");
    }
    end_prefab();
    const std::string_view name = next_word(words), from = next_word(words), base = next_word(words);
    if (!is_name(name) || (!from.empty() && (from != "from" || base.empty())) || !next_word(words).empty()) {
        wrong("it has to be: prefab NAME, or prefab NAME from OTHER");
    }
    if (number_of(all_, name) != kNone) {
        wrong(std::format("there are two prefabs called {}", name));
    }
    Prefab fresh{.name = std::string(name), .parts = {Part{.name = "root", .data = {}, .names = {}}}};
    if (!base.empty()) {
        const std::uint32_t other = number_of(all_, base);
        if (other == kNone) {
            wrong(std::format("there is no prefab {} above this line", base));
        }
        fresh.parts = all_[other].parts;
    }
    all_.push_back(std::move(fresh));
    prefab_ = &all_.back(), part_ = 0, begins_ = line_;
}

void Prefabs::Reader::begin_part(std::string_view words) {
    const std::string_view name = next_word(words), is = next_word(words), other_name = next_word(words);
    if (!is_name(name) || (!is.empty() && (is != "is" || other_name.empty())) || !next_word(words).empty()) {
        wrong("it has to be: part NAME, or part NAME is PREFAB");
    }
    std::vector<Part>& parts = prefab_->parts;
    const auto there = std::ranges::find(parts, name, &Part::name);
    part_ = static_cast<std::size_t>(there - parts.begin());
    if (there != parts.end()) {
        if (!is.empty()) {
            wrong(std::format("{} has a part {} already", prefab_->name, name));
        }
        return;  // more about one that is known
    }
    if (changes_) {
        wrong(std::format("it has no part {}", name));
    }
    if (is.empty()) {
        parts.push_back({.name = std::string(name), .data = {}, .names = {}});
        return;
    }
    const std::uint32_t other = number_of(all_, other_name);
    if (other == kNone || &all_[other] == prefab_) {
        wrong(std::format("there is no prefab {} above this one", other_name));
    }
    const auto here = [&](const std::string& part) { return part == "root" ? std::string(name) : std::format("{}/{}", name, part); };
    for (Part part : all_[other].parts) {
        part.name = here(part.name);
        for (Name& one : part.names) {
            one.part = here(one.part);
        }
        parts.push_back(std::move(part));
    }
}

void Prefabs::Reader::without(std::string_view words) {
    const Description* const what = kinds_.find(next_word(words));
    Part& part = prefab_->parts[part_];
    if (what == nullptr || !next_word(words).empty() || std::erase_if(part.data, [&](const Data& data) { return data.what == what; }) == 0) {
        wrong("it has to be: without, and one kind of data that is there");
    }
    std::erase_if(part.names, [&](const Name& name) { return name.what == what; });
}

void Prefabs::Reader::data(const Description& what, std::string_view words) {
    std::vector<Data>& all = prefab_->parts[part_].data;
    auto data = std::ranges::find(all, &what, &Data::what);
    if (data == all.end()) {
        data = all.insert(all.end(), {&what, what.fresh});
    }
    for (std::string_view word = next_word(words); !word.empty(); word = next_word(words)) {
        field(*data, word);
    }
}

void Prefabs::Reader::field(Data& data, std::string_view word) {
    const std::size_t equals = word.find('=');
    const Field* const field = data.what->find(word.substr(0, equals));
    if (equals == std::string_view::npos || field == nullptr) {
        wrong(std::format("{} has no field {}, or there is no value after it (FIELD=VALUE, without spaces)", data.what->name, word.substr(0, equals)));
    }
    const std::string_view value = word.substr(equals + 1);
    std::vector<Name>& names = prefab_->parts[part_].names;
    const auto number = static_cast<std::uint32_t>(field - data.what->fields.data());
    std::erase_if(names, [&](const Name& name) { return name.what == data.what && name.field == number; });
    if (field->type == FieldType::thing && value.starts_with('@') && field->count == 1) {
        names.push_back({data.what, number, std::string(value.substr(1))});
        return;
    }
    try {
        from_words(*field, value, data.bytes.data());
    } catch (const std::invalid_argument& error) {
        wrong(std::format("{} {}", data.what->name, error.what()));
    }
}

void Prefabs::Reader::end_prefab() {
    if (prefab_ == nullptr) {
        return;
    }
    const std::size_t line = std::exchange(line_, changes_ ? line_ : begins_);  // what is wrong with all of it is said of its first line
    for (Part& part : prefab_->parts) {
        if (part.data.empty()) {
            wrong(std::format("{} of {} has no data at all", part.name, prefab_->name));
        }
        for (Name& name : part.names) {
            const auto there = std::ranges::find(prefab_->parts, name.part, &Part::name);
            if (there == prefab_->parts.end()) {
                wrong(std::format("{} of {} names @{}, which is no part of it", part.name, prefab_->name, name.part));
            }
            name.number = static_cast<std::uint32_t>(there - prefab_->parts.begin());
        }
    }
    must_hang_well();
    line_ = line;
}

// What hang() would refuse is no prefab either, or make() would stop half way.
void Prefabs::Reader::must_hang_well() const {
    const std::vector<Part>& parts = prefab_->parts;
    const auto carrier = [&](const Part& part) -> const Part* {
        const auto on = std::ranges::find_if(part.names, [](const Name& name) { return name.what->kind == things_detail::kind_of<Hangs>(); });
        return on != part.names.end() ? &parts[on->number] : nullptr;
    };
    for (const Part& part : parts) {
        std::size_t above = 0;
        for (const Part* up = carrier(part); up != nullptr; up = carrier(*up)) {
            if (++above > parts.size()) {
                wrong(std::format("{} of {} hangs on itself, if only by way of others", part.name, prefab_->name));
            }
            const auto size = std::ranges::find(up->data, things_detail::kind_of<Sized>(), [](const Data& data) { return data.what->kind; });
            Sized by;
            if (size != up->data.end()) {
                std::memcpy(&by, size->bytes.data(), sizeof by);
            }
            if (!is_even(by)) {
                wrong(std::format("{} of {} carries {}, but {}", up->name, prefab_->name, part.name, kSkewed));
            }
        }
    }
}

}  // namespace engine
