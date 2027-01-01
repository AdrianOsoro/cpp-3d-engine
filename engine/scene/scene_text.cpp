// The text of a scene, both ways.
#include <algorithm>
#include <charconv>
#include <cstring>
#include <format>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include "engine/base/sealed_file.hpp"
#include "engine/scene/scene_record.hpp"
#include "engine/things/family.hpp"

namespace engine {

namespace {

constexpr std::uint64_t kVersion = 1;
constexpr std::string_view kSpace = " \t\r";

// In quotes, and what would end them or the line is written as a number.
std::string in_quotes(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto code = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out += '\\', out += c;
        } else if (code < 0x20 || code == 0x7f) {
            out += std::format("\\x{:02x}", code);
        } else {
            out += c;
        }
    }
    return out += '"';
}

// Nothing if it is not as in_quotes() writes it.
std::optional<std::string> out_of_quotes(std::string_view text) {
    if (text.size() < 2 || !text.starts_with('"') || !text.ends_with('"')) {
        return std::nullopt;
    }
    text = text.substr(1, text.size() - 2);
    std::string out;
    while (!text.empty()) {
        if (text[0] == '"') {
            return std::nullopt;
        }
        if (text[0] != '\\') {
            out += text[0];
            text.remove_prefix(1);
        } else if (text.size() >= 2 && (text[1] == '"' || text[1] == '\\')) {
            out += text[1];
            text.remove_prefix(2);
        } else if (text.size() >= 4 && text[1] == 'x') {
            unsigned code = 0;
            const auto [end, error] = std::from_chars(text.data() + 2, text.data() + 4, code, 16);
            if (error != std::errc{} || end != text.data() + 4) {
                return std::nullopt;
            }
            out += static_cast<char>(code);
            text.remove_prefix(4);
        } else {
            return std::nullopt;
        }
    }
    return out;
}

std::optional<std::uint64_t> to_number(std::string_view text) {
    std::uint64_t number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    return error != std::errc{} || end != text.data() + text.size() ? std::nullopt : std::optional(number);
}

// How far it is to one of `ends` that does not stand in quotes.
std::size_t until(std::string_view text, std::string_view ends) {
    bool inside = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (inside && text[i] == '\\') {
            ++i;
        } else if (text[i] == '"') {
            inside = !inside;
        } else if (!inside && ends.contains(text[i])) {
            return i;
        }
    }
    return text.size();
}

std::string_view next_word(std::string_view& text) {
    text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
    const std::string_view word = text.substr(0, until(text, kSpace));
    text.remove_prefix(word.size());
    return word;
}

void must_not_be_our_words(const Descriptions& kinds) {
    for (const std::string_view word : {"thing", "without", "end"}) {
        if (kinds.find(word) != nullptr) {
            throw std::logic_error(std::format("a kind of data is called \"{}\", which means something else in the text of a scene", word));
        }
    }
}

// SAVING

// As it will be once it has been read: a turn whose length has drifted is made even then, and everything else stays as it is.
void as_read(const Field& field, std::vector<std::byte>& bytes) { from_words(field, to_words(field, bytes.data()), bytes.data()); }

std::string reference_to_text(const SceneRecord& record, const Prefabs::Part* base, const Prefabs::Data* was, const SceneParts& parts, const Description& what, std::uint32_t number) {
    const Field& field = what.fields[number];
    std::string out;
    bool same = true;
    for (std::uint32_t which = 0; which < field.count; ++which) {
        std::uint64_t to = 0, before = 0;
        if (const SceneRecord::Reference* const one = record.find(what.kind, number, which)) {
            to = one->to;
        }
        if (was != nullptr) {
            const auto name = std::ranges::find_if(base->names, [&](const Prefabs::Name& one) { return one.what == &what && one.field == number; });
            before = name != base->names.end() ? parts.find(record.root, name->number) : 0;
        }
        same = same && to == before;
        out += (which > 0 ? ";" : "") + (to != 0 ? std::format("@{}", to) : "none");
    }
    return same ? std::string() : out;
}

std::string data_to_text(const SceneRecord& record, const SceneRecord::Data& now, const Prefabs::Data* was, const SceneParts& parts) {
    const Description& what = *now.what;
    std::string out;
    if (what.follows || (what.kind == things_detail::kind_of<Pose>() && record.find(things_detail::kind_of<Hangs>()) != nullptr)) {
        return out;
    }
    std::vector<std::byte> bytes = now.bytes;
    const std::vector<std::byte>& before = was != nullptr ? was->bytes : what.fresh;
    for (std::uint32_t i = 0; i < what.fields.size(); ++i) {
        const Field& field = what.fields[i];
        if (field.type == FieldType::thing) {
            if (const std::string text = reference_to_text(record, record.base, was, parts, what, i); !text.empty()) {
                out += std::format(" {}={}", field.name, text);
            }
            continue;
        }
        const auto same = [&] { return std::memcmp(bytes.data() + field.at, before.data() + field.at, field.size()) == 0; };
        if (same()) {
            continue;
        }
        try {
            as_read(field, bytes);
        } catch (const std::invalid_argument& error) {
            SceneBlame{}.wrong(record, 0, std::format("{} {}", what.name, error.what()));
        }
        if (!same()) {
            out += std::format(" {}={}", field.name, to_words(field, bytes.data()));
        }
    }
    return out;
}

// LOADING

class Reader {
public:
    Reader(std::string_view file, const Descriptions& kinds, const Prefabs* prefabs) : file_(file), kinds_(kinds), prefabs_(prefabs) {}
    std::vector<SceneRecord> read(std::string_view text, std::uint64_t& last) &&;

private:
    void version(std::string_view text);
    void line(std::string_view text);
    void thing(std::string_view words);
    void of_prefab(SceneRecord& record, std::string_view name);
    void without(std::string_view words);
    void data(const Description& what, std::string_view words);
    void references(const Description& what, const Field& field, std::string_view value);
    std::string text_of(std::string_view key, std::string_view value) const;
    [[noreturn]] void wrong(std::string_view why) const { throw std::runtime_error(std::format("{}, line {}: {}", file_, line_, why)); }

    std::string_view file_;
    const Descriptions& kinds_;
    const Prefabs* prefabs_;
    std::vector<SceneRecord> records_;
    std::unordered_map<std::uint64_t, std::size_t> lines_;  // of each id
    std::uint64_t last_ = 0;
    std::size_t line_ = 0;
    bool begun_ = false, ended_ = false;
};

std::vector<SceneRecord> Reader::read(std::string_view text, std::uint64_t& last) && {
    while (!text.empty()) {
        ++line_;
        const std::string_view one = text.substr(0, text.find('\n'));
        text.remove_prefix(std::min(one.size() + 1, text.size()));
        line(one.substr(0, until(one, "#")));
    }
    if (!begun_ || !ended_) {
        line_ = std::max<std::size_t>(line_, 1);
        wrong(begun_ ? "the file is cut off: its last line has to be end" : "the file is empty: the first line has to be scene 1");
    }
    std::ranges::sort(records_, {}, &SceneRecord::id);
    last = records_.empty() ? last_ : std::max(last_, records_.back().id);
    settle(records_);
    return std::move(records_);
}

void Reader::line(std::string_view text) {
    std::string_view words = text;
    const std::string_view first = next_word(words);
    if (first.empty()) {
        return;
    }
    if (!begun_) {
        version(text);
    } else if (ended_) {
        wrong("there is something after the end");
    } else if (first == "end") {
        if (!next_word(words).empty()) {
            wrong("end stands alone");
        }
        ended_ = true;
    } else if (first == "thing") {
        thing(words);
    } else if (records_.empty()) {
        wrong(std::format("\"{}\" belongs to no thing: before it there has to be a line with thing and an id", first));
    } else if (first == "without") {
        without(words);
    } else if (const Description* const what = kinds_.find(first)) {
        data(*what, words);
    } else {
        wrong(std::format("there is no kind of data called \"{}\"", first));
    }
}

void Reader::version(std::string_view text) {
    const std::string_view scene = next_word(text);
    const std::optional<std::uint64_t> number = to_number(next_word(text));
    if (scene != "scene" || !number || number == 0) {
        wrong("this is no scene: the first line has to be scene and the number of a version");
    }
    if (*number > kVersion) {
        throw NewerVersion(std::format("{}, line {}: this scene was saved by a newer version of the program: it has version {}, and this program knows only up to {}", file_, line_, *number, kVersion));
    }
    if (const std::string_view last = next_word(text); !last.empty()) {
        const std::optional<std::uint64_t> highest = last.starts_with("last=") ? to_number(last.substr(5)) : std::nullopt;
        if (!highest || !next_word(text).empty()) {
            wrong("after the version there can only be last= and the highest id that was ever given");
        }
        last_ = *highest;
    }
    begun_ = true;
}

std::string Reader::text_of(std::string_view key, std::string_view value) const {
    std::optional<std::string> text = out_of_quotes(value);
    if (!text) {
        wrong(std::format("{} has to be a text in quotes, with \\\" and \\\\ and \\x0a for what cannot stand there", key));
    }
    if (!is_utf8(*text)) {
        wrong(std::format("{} is not UTF-8", key));
    }
    return *std::move(text);
}

void Reader::thing(std::string_view words) {
    const std::optional<std::uint64_t> id = to_number(next_word(words));
    if (!id || id == 0) {
        wrong("after thing there has to be its id, a whole number from 1 to 18446744073709551615");
    }
    if (const auto [there, added] = lines_.try_emplace(*id, line_); !added) {
        wrong(std::format("there are two things with the id {}; the other one is in line {}", *id, there->second));
    }
    SceneRecord& record = records_.emplace_back();
    record.id = *id, record.line = line_;
    std::string_view prefab, root;
    std::vector<std::string_view> seen;
    for (std::string_view word = next_word(words); !word.empty(); word = next_word(words)) {
        const std::size_t equals = word.find('=');
        const std::string_view key = word.substr(0, equals), value = equals == std::string_view::npos ? std::string_view() : word.substr(equals + 1);
        if (std::ranges::contains(seen, key)) {
            wrong(std::format("{} is said twice", key));
        }
        seen.push_back(key);
        if (key == "name") {
            record.name = text_of(key, value);
        } else if (key == "model") {
            record.model.path = text_of(key, value);
        } else if (key == "part") {
            record.model.part = text_of(key, value);
        } else if (key == "prefab" && !value.empty()) {
            prefab = value;
        } else if (key == "root" && !value.empty()) {
            root = value;
        } else {
            wrong(std::format("\"{}\" is not one of name=, model=, part=, prefab= and root=", word));
        }
    }
    if (record.model.path.empty() && !record.model.part.empty()) {
        wrong("part is a part of a model, and no model is said");
    }
    if (!prefab.empty()) {
        of_prefab(record, prefab);
    }
    if (const bool is_part = record.base != nullptr && record.from.part != 0; is_part == root.empty()) {
        wrong(is_part ? "a part of a prefab needs root=@ and the id of the thing that it is a part of, or root=none" : "only a part of a prefab has a root");
    } else if (is_part && root != "none") {
        const std::optional<std::uint64_t> number = root.starts_with('@') ? to_number(root.substr(1)) : std::nullopt;
        if (!number || number == 0) {
            wrong("root has to be @ and an id, or none");
        }
        record.root = *number;
    }
}

void Reader::of_prefab(SceneRecord& record, std::string_view name) {
    const std::size_t colon = name.find(':');
    const std::optional<MadeFrom> from = prefabs_ == nullptr ? std::nullopt : prefabs_->find(name.substr(0, colon), colon == std::string_view::npos ? "root" : name.substr(colon + 1));
    if (!from) {
        wrong(prefabs_ == nullptr ? "it is made from a prefab, and this program has given the scene none" : std::format("there is no prefab {}, or it has no such part", name));
    }
    record.from = *from;
    record.base = prefabs_->part(*from);
    record.root = from->part == 0 ? record.id : 0;
    for (const Prefabs::Data& one : record.base->data) {
        record.data.push_back({.what = one.what, .bytes = one.bytes, .line = line_});
    }
    for (const Prefabs::Name& one : record.base->names) {
        record.references.push_back({.what = one.what, .field = one.field, .to = one.number, .line = line_, .from_prefab = true});
    }
}

void Reader::without(std::string_view words) {
    const Description* const what = kinds_.find(next_word(words));
    SceneRecord& record = records_.back();
    if (what == nullptr || !next_word(words).empty() || std::erase_if(record.data, [&](const SceneRecord::Data& one) { return one.what == what; }) == 0) {
        wrong("it has to be: without, and one kind of data that is there");
    }
    std::erase_if(record.references, [&](const SceneRecord::Reference& one) { return one.what == what; });
}

void Reader::data(const Description& what, std::string_view words) {
    SceneRecord& record = records_.back();
    auto data = std::ranges::find(record.data, &what, &SceneRecord::Data::what);
    if (data == record.data.end()) {
        data = record.data.insert(record.data.end(), {.what = &what, .bytes = what.fresh});
    }
    data->line = line_;
    for (std::string_view word = next_word(words); !word.empty(); word = next_word(words)) {
        const std::size_t equals = word.find('=');
        const Field* const field = what.find(word.substr(0, equals));
        if (equals == std::string_view::npos || field == nullptr) {
            wrong(std::format("{} has no field {}, or there is no value after it (FIELD=VALUE, without spaces)", what.name, word.substr(0, equals)));
        }
        if (what.follows) {
            wrong(std::format("{} follows from other data: only that it is there can be said", what.name));
        }
        data->said = true;
        if (field->type == FieldType::thing) {
            references(what, *field, word.substr(equals + 1));
            continue;
        }
        try {
            from_words(*field, word.substr(equals + 1), data->bytes.data());
        } catch (const std::invalid_argument& error) {
            wrong(std::format("{} {}", what.name, error.what()));
        }
    }
}

void Reader::references(const Description& what, const Field& field, std::string_view value) {
    std::vector<SceneRecord::Reference>& all = records_.back().references;
    const auto number = static_cast<std::uint32_t>(&field - what.fields.data());
    std::erase_if(all, [&](const SceneRecord::Reference& one) { return one.what == &what && one.field == number; });
    std::uint32_t which = 0;
    for (std::string_view left = value;; ++which) {
        const std::string_view one = left.substr(0, left.find(';'));
        if (one != "none") {
            const std::optional<std::uint64_t> to = one.starts_with('@') ? to_number(one.substr(1)) : std::nullopt;
            if (!to || to == 0) {
                wrong(std::format("{} {} has to be @ and the id of a thing, or none, not \"{}\"", what.name, field.name, one));
            }
            all.push_back({.what = &what, .field = number, .which = which, .to = *to, .line = line_});
        }
        if (one.size() == left.size()) {
            break;
        }
        left.remove_prefix(one.size() + 1);
    }
    if (which + 1 != field.count) {
        wrong(std::format("{} {} names {} things, and it has to be {}", what.name, field.name, which + 1, field.count));
    }
}

}  // namespace

bool is_utf8(std::string_view text) {
    while (!text.empty()) {
        const auto first = static_cast<unsigned char>(text[0]);
        const std::size_t more = first < 0x80 ? 0 : first < 0xc2 ? 4 : first < 0xe0 ? 1 : first < 0xf0 ? 2 : first < 0xf5 ? 3 : 4;
        if (more == 4 || text.size() <= more) {
            return false;
        }
        std::uint32_t code = more == 0 ? first : first & (0x3fU >> more);
        for (std::size_t i = 1; i <= more; ++i) {
            const auto next = static_cast<unsigned char>(text[i]);
            if ((next & 0xc0) != 0x80) {
                return false;
            }
            code = code << 6 | (next & 0x3fU);
        }
        // Written longer than it need be, half of a pair of UTF-16, or beyond the last sign.
        if ((more == 2 && (code < 0x800 || (code >= 0xd800 && code < 0xe000))) || (more == 3 && (code < 0x10000 || code > 0x10ffff))) {
            return false;
        }
        text.remove_prefix(more + 1);
    }
    return true;
}

std::string scene_to_text(std::span<const SceneRecord> records, std::uint64_t last, const Descriptions& kinds, const Prefabs* prefabs) {
    must_not_be_our_words(kinds);
    const SceneParts parts(records);
    std::string out = std::format("scene {} last={}\n", kVersion, last);
    for (const SceneRecord& record : records) {
        out += std::format("thing {}", record.id);
        for (const auto& [key, text] : {std::pair<std::string_view, const std::string&>{"name", record.name}, {"model", record.model.path}, {"part", record.model.part}}) {
            if (!text.empty()) {
                out += std::format(" {}={}", key, in_quotes(text));
            }
        }
        if (record.base != nullptr) {
            out += std::format(" prefab={}", prefabs->name_of(record.from));
            if (record.from.part != 0) {
                out += std::format(":{} root={}", record.base->name, record.root != 0 ? std::format("@{}", record.root) : "none");
            }
        }
        out += '\n';
        for (const Description& what : kinds.all()) {
            const SceneRecord::Data* const now = record.find(what.kind);
            const Prefabs::Data* was = nullptr;
            if (record.base != nullptr) {
                const auto found = std::ranges::find(record.base->data, &what, &Prefabs::Data::what);
                was = found != record.base->data.end() ? &*found : nullptr;
            }
            if (now == nullptr) {
                out += was != nullptr ? std::format("  without {}\n", what.name) : "";
            } else if (const std::string fields = data_to_text(record, *now, was, parts); was == nullptr || !fields.empty()) {
                out.append("  ").append(what.name).append(fields).append("\n");
            }
        }
    }
    return out += "end\n";
}

std::vector<SceneRecord> scene_from_text(std::string_view text, std::string_view file, const Descriptions& kinds, const Prefabs* prefabs, std::uint64_t& last) {
    must_not_be_our_words(kinds);
    return Reader(file, kinds, prefabs).read(text, last);
}

}  // namespace engine
