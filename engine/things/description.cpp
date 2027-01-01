#include "engine/things/description.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>

#include "engine/things/family.hpp"
#include "engine/things/motion.hpp"

namespace engine {

namespace {

void must_be_a_name(std::string_view name, std::string_view of) {
    if (name.empty() || !std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; })) {
        throw std::logic_error(std::format("{} is called \"{}\", but names are small letters, digits and _", of, name));
    }
}

// From where the last field ends to where the next begins there may be only what the next one's alignment asks for.
void must_be_whole(const Description& d) {
    std::uint32_t end = 0;
    std::string_view last = "its beginning";
    const auto next = [&](std::uint32_t at, std::uint32_t align, std::string_view name) {
        if (at < end) {
            throw std::logic_error(std::format("{}: {} and {} lie over each other", d.name, last, name));
        }
        if (at != (end + align - 1) / align * align) {
            throw std::logic_error(std::format("{}: between {} and {} there are {} bytes that no field describes", d.name, last, name, at - end));
        }
    };
    for (const Field& field : d.fields) {
        next(field.at, field.align, field.name);
        end = field.at + field.bytes * field.count, last = field.name;
    }
    next(d.bytes, d.align, "its end");
}

}  // namespace

const Field* Description::find(std::string_view name_of_field) const {
    const auto found = std::ranges::find(fields, name_of_field, &Field::name);
    return found == fields.end() ? nullptr : &*found;
}

const Description& Descriptions::add(std::string name, unsigned kind, std::size_t bytes, std::size_t align, std::vector<Field> fields, const void* sample) {
    must_be_a_name(name, "a kind of data");
    if (find(name) != nullptr || of_kind(kind) != nullptr) {
        throw std::logic_error(std::format("\"{}\" is described already", name));
    }
    Description d{.name = std::move(name), .kind = kind, .bytes = static_cast<std::uint32_t>(bytes), .align = static_cast<std::uint32_t>(align), .fields = std::move(fields), .fresh = std::vector<std::byte>(bytes)};
    std::ranges::sort(d.fields, {}, &Field::at);
    for (std::size_t i = 0; i < d.fields.size(); ++i) {
        const Field& field = d.fields[i];
        must_be_a_name(field.name, std::format("a field of {}", d.name));
        if (d.find(field.name) != &field) {
            throw std::logic_error(std::format("{} has two fields called {}", d.name, field.name));
        }
        std::memcpy(d.fresh.data() + field.at, static_cast<const std::byte*>(sample) + field.at, field.size());
    }
    if (!d.fields.empty()) {
        must_be_whole(d);
    }
    return all_.emplace_back(std::move(d));
}

void Descriptions::add_engine_kinds() {
    add<Pose>("pose", field("at", &Pose::at), field("turn", &Pose::turn));
    add<Drives>("drives", field("value", &Drives::value));
    add<Hangs>("hangs", field("on", &Hangs::on), field("at", &Hangs::where, &Local::at), field("turn", &Hangs::where, &Local::turn));
    add<Sized>("size", field("by", &Sized::by).within(kSmallestSize, kLargestSize));
    add<Before>("before", field("at", &Before::pose, &Pose::at), field("turn", &Before::pose, &Pose::turn), field("drives", &Before::drives, &Drives::value));
    follows<Before>();
}

const Description* Descriptions::find(std::string_view name) const {
    const auto found = std::ranges::find(all_, name, &Description::name);
    return found == all_.end() ? nullptr : &*found;
}

const Description* Descriptions::of_kind(unsigned kind) const {
    const auto found = std::ranges::find(all_, kind, &Description::kind);
    return found == all_.end() ? nullptr : &*found;
}

Description& Descriptions::change(unsigned kind) {
    const auto found = std::ranges::find(all_, kind, &Description::kind);
    if (found == all_.end()) {
        throw std::logic_error("this kind of data has not been described");
    }
    return *found;
}

}  // namespace engine
