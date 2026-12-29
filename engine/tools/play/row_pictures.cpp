#include "engine/tools/play/row_pictures.hpp"

#include <algorithm>
#include <exception>
#include <utility>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/adapter/replica_play.hpp"
#include "engine/draw/side_view.hpp"

namespace tools {

using namespace engine;

namespace {

std::vector<RowThing> things_of(const std::filesystem::path& colours, const std::vector<std::string>& names) {
    std::vector<std::string> with_air{"minecraft:air"};  // it wants air first, as in every region
    with_air.insert(with_air.end(), names.begin(), names.end());
    replica::Appearance appearance(colours);  // of its own, since the world's is busy on other threads
    const std::vector<Look> looks = appearance.looks_of(with_air);
    std::vector<RowThing> out;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const Look& look = looks[i + 1];
        const Material material = appearance.materials()[look.material[index_of(Side::north)]];
        RowThing& thing = out.emplace_back(RowThing{replica::label_of(names[i]), {material.red, material.green, material.blue}, side_view(look.boxes)});
        if (names[i].contains("_door[")) {  // both halves, so half as wide as it is high
            thing.shape = {{4, 0, 12, 16}};
        } else if (names[i].contains("ladder")) {
            thing.shape = {{2, 0, 4, 16}, {12, 0, 14, 16}, {4, 2, 12, 4}, {4, 7, 12, 9}, {4, 12, 12, 14}};
        }
    }
    return out;
}

}  // namespace

bool RowPictures::want(std::span<const std::string> names) {
    bool changed = false;
    {
        const std::scoped_lock hold(shared_->mutex);
        changed = !shared_->fresh.empty();
        known_.merge(shared_->fresh);
    }
    if (std::ranges::equal(names, wanted_)) {
        return changed;
    }
    wanted_.assign(names.begin(), names.end());
    std::vector<std::string> missing;
    for (const std::string& name : names) {
        if (!name.empty() && name != "minecraft:air" && asked_.insert(name).second) {
            missing.push_back(name);
        }
    }
    if (missing.empty()) {
        return true;
    }
    errands_.send_urgent([shared = shared_, colours = colours_, missing = std::move(missing)] {
        std::vector<RowThing> things;
        try {
            things = things_of(colours, missing);
        } catch (const std::exception&) {  // the land tells what is wrong with the colours; here the names must do
            things.clear();
            for (const std::string& name : missing) {
                things.push_back({.name = replica::label_of(name)});
            }
        }
        const std::scoped_lock hold(shared->mutex);
        for (std::size_t i = 0; i < missing.size(); ++i) {
            shared->fresh.emplace(missing[i], std::move(things[i]));
        }
    });
    return true;
}

const RowThing& RowPictures::of(const std::string& name) const {
    static const RowThing nothing;
    const auto found = known_.find(name);
    return found == known_.end() ? nothing : found->second;
}

}  // namespace tools
