#include "engine/scene/scene_record.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <stdexcept>

#include "engine/things/family.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kNobody = 0xffffffff;

std::uint32_t place_of(std::span<const SceneRecord> records, std::uint64_t id) {
    const auto found = std::ranges::lower_bound(records, id, {}, &SceneRecord::id);
    return found == records.end() || found->id != id ? kNobody : static_cast<std::uint32_t>(found - records.begin());
}

Sized size_of(const SceneRecord& record) {
    Sized size;
    if (const SceneRecord::Data* const data = record.find(things_detail::kind_of<Sized>())) {
        std::memcpy(&size, data->bytes.data(), sizeof size);
    }
    return size;
}

void check_alone(std::span<const SceneRecord> records, const SceneRecord& record, const SceneBlame& blame) {
    if (record.data.empty()) {
        blame.wrong(record, record.line, "it has no data at all that could be saved");
    }
    for (const SceneRecord::Reference& one : record.references) {
        if (place_of(records, one.to) == kNobody) {
            blame.wrong(record, one.line, std::format("{} {} names @{}, and there is no such thing", one.what->name, one.what->fields[one.field].name, one.to));
        }
    }
    if (record.base != nullptr && record.from.part != 0 && record.root != 0) {
        const std::uint32_t root = place_of(records, record.root);
        if (root == kNobody || records[root].base == nullptr || records[root].from.part != 0 || records[root].from.prefab != record.from.prefab) {
            blame.wrong(record, record.line, std::format("its root @{} is not a thing made from the same prefab", record.root));
        }
    }
}

}  // namespace

const SceneRecord::Data* SceneRecord::find(unsigned kind) const {
    const auto found = std::ranges::find(data, kind, [](const Data& one) { return one.what->kind; });
    return found == data.end() ? nullptr : &*found;
}

const SceneRecord::Reference* SceneRecord::find(unsigned kind, std::uint32_t field, std::uint32_t which) const {
    const auto found = std::ranges::find_if(references, [&](const Reference& one) { return one.what->kind == kind && one.field == field && one.which == which; });
    return found == references.end() ? nullptr : &*found;
}

void SceneBlame::wrong(const SceneRecord& record, std::size_t line, std::string_view why) const {
    const std::string who = record.name.empty() ? std::format("thing {}", record.id) : std::format("thing {} (\"{}\")", record.id, record.name);
    throw std::runtime_error(file.empty() ? std::format("the scene cannot be saved: {}: {}", who, why) : std::format("{}, line {}: {}: {}", file, line, who, why));
}

SceneParts::SceneParts(std::span<const SceneRecord> records) {
    for (const SceneRecord& record : records) {
        if (record.base != nullptr && record.root != 0) {
            all_.push_back({record.root, record.from.part, record.id});
        }
    }
    std::ranges::sort(all_);
}

std::uint64_t SceneParts::find(std::uint64_t root, std::uint32_t part) const {
    const auto found = std::ranges::lower_bound(all_, One{root, part, 0});  // if a game has copied a part, the one with the lowest id
    return root != 0 && found != all_.end() && found->root == root && found->part == part ? found->id : 0;
}

void settle(std::vector<SceneRecord>& records) {
    const SceneParts parts(records);
    for (SceneRecord& record : records) {
        for (SceneRecord::Reference& one : record.references) {
            if (one.from_prefab) {
                one.to = parts.find(record.root, static_cast<std::uint32_t>(one.to));
                one.from_prefab = false;
            }
        }
        std::erase_if(record.references, [](const SceneRecord::Reference& one) { return one.to == 0; });
    }
}

std::vector<SceneHanging> check(std::span<const SceneRecord> records, const SceneBlame& blame) {
    const unsigned hangs = things_detail::kind_of<Hangs>(), pose = things_detail::kind_of<Pose>();
    std::vector<SceneHanging> all;
    std::vector<std::uint32_t> of(records.size(), kNobody);  // where in `all` a record is
    for (std::uint32_t i = 0; i < records.size(); ++i) {
        const SceneRecord& record = records[i];
        check_alone(records, record, blame);
        const SceneRecord::Data* const data = record.find(hangs);
        if (data == nullptr) {
            continue;
        }
        const SceneRecord::Reference* const on = record.find(hangs, static_cast<std::uint32_t>(data->what->find("on") - data->what->fields.data()));
        if (on == nullptr) {
            blame.wrong(record, data->line, "it hangs, but on nobody");
        }
        const std::uint32_t parent = place_of(records, on->to);
        if (records[parent].find(pose) == nullptr) {
            blame.wrong(record, data->line, std::format("it hangs on @{}, which has no pose", on->to));
        }
        if (const SceneRecord::Data* const own = record.find(pose); own != nullptr && own->said) {
            blame.wrong(record, own->line, "it hangs on another one, so where it is follows from that: say it in hangs, and only pose here");
        }
        of[i] = static_cast<std::uint32_t>(all.size());
        all.push_back({.child = i, .parent = parent});
    }
    const auto line_of = [&](const SceneHanging& one) { return records[one.child].find(hangs)->line; };
    std::vector<std::uint32_t> way;
    for (std::uint32_t i = 0; i < all.size(); ++i) {
        way.clear();
        std::uint32_t at = i;
        for (; at != kNobody && all[at].depth == 0; at = of[all[at].parent]) {
            way.push_back(at);
            if (way.size() > all.size()) {
                blame.wrong(records[all[i].child], line_of(all[i]), "it hangs on itself, if only by way of others");
            }
        }
        for (auto up = way.rbegin(); up != way.rend(); ++up) {
            SceneHanging& one = all[*up];
            const std::uint32_t above = of[one.parent];
            one.depth = above == kNobody ? 1 : all[above].depth + 1;
            const Sized carrier = size_of(records[one.parent]), own = size_of(records[one.child]);
            if (!is_even(carrier)) {
                blame.wrong(records[one.child], line_of(one), std::format("it hangs on @{}, but {}", records[one.parent].id, kSkewed));
            }
            one.larger = (above == kNobody ? 1 : all[above].larger) * carrier.by.x;
            for (const float by : {one.larger, one.larger * own.by.x, one.larger * own.by.y, one.larger * own.by.z}) {
                if (!(by >= static_cast<float>(kSmallestSize) && by <= static_cast<float>(kLargestSize))) {
                    blame.wrong(records[one.child], line_of(one), std::format("together with those on whom it hangs it is {} times as large as it was modelled, and only {} to {} are allowed", by, kSmallestSize, kLargestSize));
                }
            }
        }
    }
    std::ranges::stable_sort(all, {}, &SceneHanging::depth);
    return all;
}

}  // namespace engine
