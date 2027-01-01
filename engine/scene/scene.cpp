#include "engine/scene/scene.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <limits>
#include <stdexcept>
#include <utility>

#include "engine/base/files.hpp"
#include "engine/scene/scene_record.hpp"
#include "engine/things/family.hpp"

namespace engine {

namespace {

// Descriptions are compared by where they are.
void must_fit(const Descriptions& kinds, const Prefabs* prefabs) {
    if (prefabs != nullptr && &prefabs->kinds() != &kinds) {
        throw std::logic_error("the prefabs of a scene have to be made with the same Descriptions as the scene");
    }
}

}  // namespace

Scene::Scene(const Descriptions& kinds, const Prefabs* prefabs, std::size_t most) : kinds_(&kinds), prefabs_(prefabs), things_(std::make_unique<Things>(most)), models_(1) { must_fit(kinds, prefabs); }
Scene::~Scene() = default;
Scene::Scene(Scene&&) noexcept = default;
Scene& Scene::operator=(Scene&&) noexcept = default;

// WHO IS IN IT

std::uint32_t Scene::entry_of(Thing thing) const {
    if (!things_->alive(thing) || thing.slot >= of_slot_.size()) {
        return kNone;
    }
    const std::uint32_t entry = of_slot_[thing.slot];
    return entry != kNone && entries_[entry].thing == thing ? entry : kNone;
}

const Scene::Entry& Scene::must_be_here(Thing thing) const {
    const std::uint32_t entry = entry_of(thing);
    if (entry == kNone) {
        throw std::invalid_argument("this thing is gone, or it was never added to the scene");
    }
    return entries_[entry];
}
Scene::Entry& Scene::must_be_here(Thing thing) { return const_cast<Entry&>(std::as_const(*this).must_be_here(thing)); }

SceneId Scene::add(Thing thing) {
    if (const std::uint32_t entry = entry_of(thing); entry != kNone) {
        return entries_[entry].id;
    }
    if (last_ == std::numeric_limits<std::uint64_t>::max()) {
        throw std::length_error("the scene has given its last id");
    }
    const SceneId id{last_ + 1};
    add(thing, id);
    return id;
}

void Scene::add(Thing thing, SceneId id) {
    if (!things_->alive(thing) || id == SceneId{}) {
        throw std::invalid_argument(id == SceneId{} ? "0 is no id for a thing" : "a thing that is gone cannot be added to a scene");
    }
    const auto number = static_cast<std::uint64_t>(id);
    if (const Thing other = find(id); other != Thing{}) {
        if (other != thing) {
            throw std::invalid_argument(std::format("the id {} belongs to another thing", number));
        }
        return;
    }
    if (entry_of(thing) != kNone) {
        throw std::invalid_argument(std::format("the thing has the id {} already", static_cast<std::uint64_t>(id_of(thing))));
    }
    // Entries of things that are gone: one that had this id, and one whose slot this thing has now.
    if (const auto old = of_id_.find(number); old != of_id_.end()) {
        forget(old->second);
    }
    if (of_slot_.size() <= thing.slot) {
        of_slot_.resize(std::max<std::size_t>(things_->slots(), of_slot_.size() * 3 / 2), kNone);
    }
    if (const std::uint32_t old = of_slot_[thing.slot]; old != kNone) {
        forget(old);
    }
    const auto entry = static_cast<std::uint32_t>(entries_.size());
    entries_.push_back({.id = id, .thing = thing, .model = 0, .name = {}});
    of_id_.emplace(number, entry);
    of_slot_[thing.slot] = entry;
    in_order_ = in_order_ && (by_id_.empty() || entries_[by_id_.back()].id < id);
    if (in_order_) {
        by_id_.push_back(entry);
    }
    last_ = std::max(last_, number);
}

Thing Scene::make(std::string_view prefab, const Pose& at, std::string_view changes) {
    if (prefabs_ == nullptr) {
        throw std::invalid_argument("the scene has no prefabs");
    }
    std::vector<Thing> made;
    const Thing root = prefabs_->make(*things_, prefab, at, changes, &made);
    for (const Thing thing : made) {
        add(thing);
    }
    return root;
}

void Scene::leave(Thing thing) {
    if (const std::uint32_t entry = entry_of(thing); entry != kNone) {
        forget(entry);
    }
}

// The last entry moves into the gap.
void Scene::forget(std::uint32_t entry) {
    of_id_.erase(static_cast<std::uint64_t>(entries_[entry].id));
    of_slot_[entries_[entry].thing.slot] = kNone;
    if (entry + 1 != entries_.size()) {
        entries_[entry] = std::move(entries_.back());
        of_id_[static_cast<std::uint64_t>(entries_[entry].id)] = entry;
        of_slot_[entries_[entry].thing.slot] = entry;
    }
    entries_.pop_back();
    in_order_ = false;
}

void Scene::sort() const {
    if (in_order_) {
        return;
    }
    by_id_.resize(entries_.size());
    for (std::uint32_t i = 0; i < by_id_.size(); ++i) {
        by_id_[i] = i;
    }
    std::ranges::sort(by_id_, {}, [&](std::uint32_t entry) { return entries_[entry].id; });
    in_order_ = true;
}

SceneId Scene::id_of(Thing thing) const {
    const std::uint32_t entry = entry_of(thing);
    return entry == kNone ? SceneId{} : entries_[entry].id;
}

Thing Scene::find(SceneId id) const {
    const auto found = of_id_.find(static_cast<std::uint64_t>(id));
    return found != of_id_.end() && things_->alive(entries_[found->second].thing) ? entries_[found->second].thing : Thing{};
}

Thing Scene::find(std::string_view name) const {
    sort();
    for (const std::uint32_t entry : by_id_) {
        if (entries_[entry].name == name && things_->alive(entries_[entry].thing)) {
            return entries_[entry].thing;
        }
    }
    return {};
}

std::vector<Thing> Scene::all() const {
    sort();
    std::vector<Thing> out;
    out.reserve(by_id_.size());
    for (const std::uint32_t entry : by_id_) {
        if (things_->alive(entries_[entry].thing)) {
            out.push_back(entries_[entry].thing);
        }
    }
    return out;
}

void Scene::call(Thing thing, std::string_view name) {
    Entry& entry = must_be_here(thing);
    if (!is_utf8(name)) {
        throw std::invalid_argument("the name of a thing has to be UTF-8");
    }
    entry.name = name;
}

void Scene::show(Thing thing, SceneModel model) {
    Entry& entry = must_be_here(thing);
    if (!is_utf8(model.path) || !is_utf8(model.part)) {
        throw std::invalid_argument("the path and the part of a model have to be UTF-8");
    }
    if (model.path.empty() && !model.part.empty()) {
        throw std::invalid_argument("a part of no model");
    }
    entry.model = number_of(std::move(model));
}

std::uint32_t Scene::number_of(SceneModel model) {
    if (model.path.empty()) {
        return 0;
    }
    std::string key = std::format("{} {}{}", model.path.size(), model.path, model.part);  // with the length, or "a" + "bc" would be "ab" + "c"
    const auto [there, added] = model_numbers_.try_emplace(std::move(key), static_cast<std::uint32_t>(models_.size()));
    if (added) {
        models_.push_back(std::move(model));
    }
    return there->second;
}

const std::string& Scene::name_of(Thing thing) const { return must_be_here(thing).name; }
const SceneModel& Scene::model_of(Thing thing) const { return models_[must_be_here(thing).model]; }

void Scene::renew(const Prefabs& prefabs) {
    must_fit(*kinds_, &prefabs);
    if (prefabs_ != nullptr) {
        prefabs.renew(*things_, *prefabs_);
    }
    prefabs_ = &prefabs;
}

// SAVING AND LOADING

std::vector<SceneRecord> Scene::records() const {
    sort();
    std::vector<SceneRecord> out;
    out.reserve(by_id_.size());
    for (const std::uint32_t number : by_id_) {
        const Entry& entry = entries_[number];
        if (!things_->alive(entry.thing)) {
            continue;
        }
        SceneRecord& record = out.emplace_back();
        record.id = static_cast<std::uint64_t>(entry.id), record.name = entry.name, record.model = models_[entry.model];
        // 0 for whoever is gone. Whoever is there and not in the scene would be lost without a word.
        const auto id_for = [&](Thing thing, std::string_view what) {
            const SceneId id = id_of(thing);
            if (id == SceneId{} && things_->alive(thing)) {
                SceneBlame{}.wrong(record, 0, std::format("{} is a thing that is not in the scene: add() it, or name another one", what));
            }
            return static_cast<std::uint64_t>(id);
        };
        const auto* const from = static_cast<const MadeFrom*>(things_->get_any(entry.thing, things_detail::kind_of<MadeFrom>()));
        if (from != nullptr && prefabs_ != nullptr && (record.base = prefabs_->part(*from)) != nullptr) {
            record.from = {from->prefab, from->part, {}};
            const auto* const of_root = static_cast<const MadeFrom*>(things_->get_any(from->root, things_detail::kind_of<MadeFrom>()));
            const bool has_root = of_root != nullptr && of_root->prefab == from->prefab && of_root->part == 0;
            record.root = from->part == 0 ? record.id : has_root ? id_for(from->root, "the root of its prefab") : 0;
        }
        for (const Description& what : kinds_->all()) {
            const auto* const bytes = static_cast<const std::byte*>(things_->get_any(entry.thing, what.kind));
            if (bytes == nullptr || (what.kind == things_detail::kind_of<Hangs>() && things_->get_any(reinterpret_cast<const Hangs*>(bytes)->on, things_detail::kind_of<Pose>()) == nullptr)) {
                continue;
            }
            record.data.push_back({.what = &what, .bytes = {bytes, bytes + what.bytes}});
            for (std::uint32_t field = 0; field < what.fields.size() && !what.follows; ++field) {
                for (std::uint32_t which = 0; what.fields[field].type == FieldType::thing && which < what.fields[field].count; ++which) {
                    Thing to;
                    std::memcpy(&to, bytes + what.fields[field].place(which), sizeof to);
                    if (const std::uint64_t id = id_for(to, std::format("{} {}", what.name, what.fields[field].name)); id != 0) {
                        record.references.push_back({.what = &what, .field = field, .which = which, .to = id});
                    }
                }
            }
        }
    }
    return out;
}

std::string Scene::write() const {
    const std::vector<SceneRecord> all = records();
    check(all, {});
    return scene_to_text(all, last_, *kinds_, prefabs_);
}

void Scene::read(std::string_view text, std::string_view name) {
    std::uint64_t last = 0;
    std::vector<SceneRecord> records = scene_from_text(text, name, *kinds_, prefabs_, last);
    const std::vector<SceneHanging> hanging = check(records, {name.empty() ? "scene" : name});

    Scene fresh(*kinds_, prefabs_);
    fresh.things_ = Things::instead_of(*things_);
    Things& things = *fresh.things_;
    std::vector<Thing> made;
    made.reserve(records.size());
    std::vector<AnyData> data;
    const auto thing_of = [&](std::uint64_t id) { return id == 0 ? Thing{} : fresh.find(SceneId{id}); };
    for (SceneRecord& record : records) {
        data.clear();
        for (const SceneRecord::Data& one : record.data) {
            data.push_back({one.what->kind, one.bytes.data()});
        }
        if (record.base != nullptr) {
            data.push_back({things_detail::kind_of<MadeFrom>(), &record.from});
        }
        made.push_back(things.make_any(data));
        fresh.add(made.back(), SceneId{record.id});
        Entry& entry = fresh.entries_.back();
        entry.name = std::move(record.name);
        entry.model = fresh.number_of(std::move(record.model));
    }
    // Only now everybody has a handle.
    for (std::size_t i = 0; i < records.size(); ++i) {
        SceneRecord& record = records[i];
        if (record.base != nullptr) {
            things.get<MadeFrom>(made[i])->root = thing_of(record.root);
        }
        for (const SceneRecord::Reference& one : record.references) {
            std::vector<std::byte>& bytes = std::ranges::find(record.data, one.what, &SceneRecord::Data::what)->bytes;
            const Thing to = thing_of(one.to);
            std::memcpy(bytes.data() + one.what->fields[one.field].place(one.which), &to, sizeof to);
            things.set_any(made[i], {one.what->kind, bytes.data()});
        }
    }
    for (const SceneHanging& one : hanging) {  // parents first
        if (Pose* const pose = things.get<Pose>(made[one.child])) {
            *pose = carried_pose(*things.get<const Pose>(made[one.parent]), things.get<const Hangs>(made[one.child])->where, one.larger);
        }
    }
    things.each<const Pose, Before>([](const Pose& pose, Before& before) { before.pose = pose; });
    things.each<const Drives, Before>([](const Drives& drives, Before& before) { before.drives = drives; });
    fresh.last_ = last;
    *this = std::move(fresh);
}

void Scene::save(const std::filesystem::path& file) const { write_through(file, write()); }

void Scene::load(const std::filesystem::path& file) {
    const InputFile input(file);
    const Bytes bytes = input.read(0, input.size());
    read({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, file.string());
}

}  // namespace engine
