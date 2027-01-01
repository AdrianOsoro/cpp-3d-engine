#include "engine/things/prefab.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>
#include <utility>

#include "engine/things/family.hpp"
#include "engine/things/prefab_read.hpp"

namespace engine {

namespace {

bool same(const Field& field, const std::byte* a, const std::byte* b) { return std::memcmp(a + field.at, b + field.at, field.size()) == 0; }

// Where it is says itself what it hangs on, so its pose is nothing of its own.
bool follows(Things& things, Thing thing, const Description& what) {
    return what.follows || (what.kind == things_detail::kind_of<Pose>() && things.get<const Hangs>(thing) != nullptr);
}

}  // namespace

Prefabs::Prefabs(const Descriptions& kinds, std::string_view text) : kinds_(&kinds) {
    if (kinds.of<MadeFrom>() != nullptr) {
        throw std::logic_error("MadeFrom is for the prefabs themselves, and not to be described");
    }
    all_ = Reader(kinds).read(text);
}

const Prefabs::Part* Prefabs::part(const MadeFrom& from) const { return from.prefab < all_.size() && from.part < all_[from.prefab].parts.size() ? &all_[from.prefab].parts[from.part] : nullptr; }

std::optional<MadeFrom> Prefabs::find(std::string_view prefab, std::string_view part) const {
    const std::uint32_t number = number_of(all_, prefab);
    if (number == kNone) {
        return std::nullopt;
    }
    const std::vector<Part>& parts = all_[number].parts;
    const auto found = std::ranges::find(parts, part, &Part::name);
    return found == parts.end() ? std::nullopt : std::optional(MadeFrom{number, static_cast<std::uint32_t>(found - parts.begin()), {}});
}

std::uint32_t Prefabs::number_of(const std::vector<Prefab>& all, std::string_view name) {
    const auto found = std::ranges::find(all, name, &Prefab::name);
    return found == all.end() ? kNone : static_cast<std::uint32_t>(found - all.begin());
}

std::vector<std::string_view> Prefabs::names() const {
    std::vector<std::string_view> out;
    out.reserve(all_.size());
    for (const Prefab& prefab : all_) {
        out.push_back(prefab.name);
    }
    return out;
}

Thing Prefabs::make(Things& things, std::string_view name, const Pose& at, std::string_view changes, std::vector<Thing>* all) const {
    const std::uint32_t number = number_of(all_, name);
    if (number == kNone) {
        throw std::invalid_argument(std::format("there is no prefab called \"{}\"", name));
    }
    const Prefab* prefab = &all_[number];
    Prefab changed;
    if (!changes.empty()) {
        changed = *prefab;
        Reader(*kinds_).change(changed, changes);
        prefab = &changed;
    }
    std::vector<Thing> made;
    std::vector<AnyData> data;
    for (const Part& part : prefab->parts) {
        data.clear();
        for (const Data& one : part.data) {
            data.push_back({one.what->kind, one.bytes.data()});
        }
        const MadeFrom from{number, static_cast<std::uint32_t>(made.size()), made.empty() ? Thing{} : made[0]};
        data.push_back({things_detail::kind_of<MadeFrom>(), &from});
        made.push_back(things.make_any(data));
    }
    things.get<MadeFrom>(made[0])->root = made[0];
    if (Pose* const pose = things.get<Pose>(made[0])) {
        *pose = at;
    }
    for (std::size_t i = 0; i < made.size(); ++i) {
        for (const Name& one : prefab->parts[i].names) {
            const auto* const old = static_cast<const std::byte*>(things.get_any(made[i], one.what->kind));
            std::vector<std::byte> bytes(old, old + one.what->bytes);
            std::memcpy(bytes.data() + one.what->fields[one.field].at, &made[one.number], sizeof(Thing));
            things.set_any(made[i], {one.what->kind, bytes.data()});
        }
    }
    // Those on whom others hang may stand anywhere in the text: so again until nothing moves any more. In a ring it never would.
    bool moved = true;
    for (std::size_t round = 0; moved && round < made.size(); ++round) {
        moved = false;
        for (const Thing thing : made) {
            if (const Hangs* const hangs = things.get<const Hangs>(thing)) {
                Pose* const pose = things.get<Pose>(thing);
                const Pose* const on = things.get<const Pose>(hangs->on);
                if (on != nullptr && pose != nullptr) {
                    const Pose there = carried_pose(*on, hangs->where, carried_size(things, hangs->on));
                    moved = moved || there.at != pose->at || there.turn != pose->turn;
                    *pose = there;
                }
            }
        }
    }
    for (const Thing thing : made) {
        Before* const before = things.get<Before>(thing);
        const Pose* const pose = things.get<const Pose>(thing);
        if (before != nullptr && pose != nullptr) {
            before->pose = *pose;
        }
    }
    const Thing root = made[0];
    if (all != nullptr) {
        *all = std::move(made);
    }
    return root;
}

std::vector<Thing> Prefabs::parts(Things& things, Thing root) const {
    std::vector<std::pair<std::uint32_t, Thing>> found;
    things.each<const MadeFrom>([&](Thing thing, const MadeFrom& from) {
        if (from.root == root) {
            found.emplace_back(from.part, thing);
        }
    });
    std::ranges::sort(found, {}, &std::pair<std::uint32_t, Thing>::first);
    std::vector<Thing> out;
    out.reserve(found.size());
    for (const auto& [part, thing] : found) {
        out.push_back(thing);
    }
    return out;
}

std::string Prefabs::changes(Things& things, Thing root) const {
    std::string out;
    for (const Thing thing : parts(things, root)) {
        const MadeFrom from = *things.get<const MadeFrom>(thing);
        const Part& part = all_.at(from.prefab).parts.at(from.part);
        std::string here;
        for (const Description& what : kinds_->all()) {
            const auto* const now = static_cast<const std::byte*>(things.get_any(thing, what.kind));
            const auto was = std::ranges::find(part.data, &what, &Data::what);
            if (now == nullptr) {
                here += was != part.data.end() ? std::format("without {}\n", what.name) : "";
                continue;
            }
            if (follows(things, thing, what) || (thing == root && what.kind == things_detail::kind_of<Pose>())) {
                continue;
            }
            std::string fields;
            for (const Field& field : what.fields) {
                if (field.type != FieldType::thing && !same(field, now, was != part.data.end() ? was->bytes.data() : what.fresh.data())) {
                    fields += std::format(" {}={}", field.name, to_words(field, now));
                }
            }
            here += was == part.data.end() || !fields.empty() ? what.name + fields + "\n" : "";
        }
        out += here.empty() || from.part == 0 ? here : std::format("part {}\n{}", part.name, here);
    }
    return out;
}

void Prefabs::renew(Things& things, const Prefabs& old) const {
    std::vector<std::pair<Thing, MadeFrom>> all;
    things.each<const MadeFrom>([&](Thing thing, const MadeFrom& from) { all.emplace_back(thing, from); });
    std::vector<std::byte> bytes;
    for (auto& [thing, from] : all) {
        const Prefab& was_prefab = old.all_.at(from.prefab);
        const Part& was = was_prefab.parts.at(from.part);
        const std::uint32_t number = number_of(all_, was_prefab.name);
        const Part* now = nullptr;
        if (number != kNone) {
            const auto part = std::ranges::find(all_[number].parts, was.name, &Part::name);
            now = part != all_[number].parts.end() ? &*part : nullptr;
        }
        if (now == nullptr) {
            things.take_away<MadeFrom>(thing);
            continue;
        }
        things.set(thing, MadeFrom{number, static_cast<std::uint32_t>(now - all_[number].parts.data()), from.root});
        for (const Data& data : was.data) {
            if (std::ranges::find(now->data, data.what->name, [](const Data& d) -> const std::string& { return d.what->name; }) == now->data.end()) {
                things.take_away_any(thing, data.what->kind);
            }
        }
        for (const Data& data : now->data) {
            const Description& what = *data.what;
            const auto before = std::ranges::find(was.data, what.kind, [](const Data& d) { return d.what->kind; });
            const auto* const has = static_cast<const std::byte*>(things.get_any(thing, what.kind));
            if (before == was.data.end() && has == nullptr) {
                things.set_any(thing, {what.kind, data.bytes.data()});  // new in the prefab
                continue;
            }
            if (before == was.data.end() || has == nullptr || follows(things, thing, what)) {
                continue;  // it got this by itself, or lost it
            }
            bytes.assign(has, has + what.bytes);
            for (const Field& field : what.fields) {
                if (field.type != FieldType::thing && same(field, has, before->bytes.data())) {
                    std::memcpy(bytes.data() + field.at, data.bytes.data() + field.at, field.size());
                }
            }
            things.set_any(thing, {what.kind, bytes.data()});
        }
    }
}

}  // namespace engine
