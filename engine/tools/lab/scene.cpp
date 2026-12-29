#include "engine/tools/lab/scene.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace lab {

namespace {

// Made by the first entry that needs it: in which order the files of a program begin, nobody can say.
std::vector<const SceneEntry*>& entries() {
    static std::vector<const SceneEntry*> all;
    return all;
}

}  // namespace

SceneEntry::SceneEntry(std::string_view the_name, std::string_view the_look_at, std::function<std::unique_ptr<Scene>(engine::Host&)> the_make)
    : name(the_name), look_at(the_look_at), make(std::move(the_make)) {
    entries().push_back(this);
}

const std::vector<const SceneEntry*>& scenes() {
    std::vector<const SceneEntry*>& all = entries();
    std::ranges::sort(all, {}, [](const SceneEntry* entry) { return entry->name; });
    if (const auto twice = std::ranges::adjacent_find(all, {}, [](const SceneEntry* entry) { return entry->name; }); twice != all.end()) {
        throw std::logic_error("two scenes are called " + std::string((*twice)->name));
    }
    return all;
}

}  // namespace lab
