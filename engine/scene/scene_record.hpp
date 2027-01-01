// What a file says of one thing. Saving and loading both go by way of these and check them with the same function, so nothing is written that could not be read. Only for the
// files of this folder.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/scene/scene.hpp"

namespace engine {

struct SceneRecord {
    struct Data {
        const Description* what = nullptr;
        std::vector<std::byte> bytes;  // fields that name a thing are empty here
        std::size_t line = 0;
        bool said = false;  // the file gives fields of it
    };
    struct Reference {
        const Description* what = nullptr;
        std::uint32_t field = 0, which = 0;  // which: in the row
        std::uint64_t to = 0;
        std::size_t line = 0;
        bool from_prefab = false;  // `to` is the number of a part until settle() has been called
    };
    std::uint64_t id = 0;
    std::size_t line = 0;
    std::string name;
    SceneModel model;
    const Prefabs::Part* base = nullptr;  // of its prefab
    MadeFrom from;                        // without the root
    std::uint64_t root = 0;
    std::vector<Data> data;
    std::vector<Reference> references;  // only those that name one

    const Data* find(unsigned kind) const;
    const Reference* find(unsigned kind, std::uint32_t field, std::uint32_t which = 0) const;
};

// Says what is wrong, and with whom: with the file and the line if there is a file, else with the thing. Throws std::runtime_error.
struct SceneBlame {
    std::string_view file;  // empty when saving
    [[noreturn]] void wrong(const SceneRecord& record, std::size_t line, std::string_view why) const;
};

// Which things are the parts of which.
class SceneParts {
public:
    explicit SceneParts(std::span<const SceneRecord> records);
    std::uint64_t find(std::uint64_t root, std::uint32_t part) const;  // the id, 0 if there is none

private:
    struct One {
        std::uint64_t root;
        std::uint32_t part;
        std::uint64_t id;
        friend auto operator<=>(const One&, const One&) = default;
    };
    std::vector<One> all_;
};

// What `from_prefab` names becomes an id, or nothing if that part is not there.
void settle(std::vector<SceneRecord>& records);

struct SceneHanging {  // one that hangs on another
    std::uint32_t child = 0, parent = 0, depth = 0;
    float larger = 1;  // as carried_size()
};
// `records` by rising ids. Throws by `blame` if anything does not fit together. Gives those that hang, parents first.
std::vector<SceneHanging> check(std::span<const SceneRecord> records, const SceneBlame& blame);

// The text, both ways. Reading sorts by id and settles, but what only all of them together show is for check().
std::string scene_to_text(std::span<const SceneRecord> records, std::uint64_t last, const Descriptions& kinds, const Prefabs* prefabs);
std::vector<SceneRecord> scene_from_text(std::string_view text, std::string_view file, const Descriptions& kinds, const Prefabs* prefabs, std::uint64_t& last);
bool is_utf8(std::string_view text);

// Beside the old file, to the disk, and then in its place: as write_sealed() of base/sealed_file.hpp, but the bytes stay as they are, so that people can read them, and there is
// no older file. Throws std::runtime_error, and even then there is a whole one.
void write_through(const std::filesystem::path& file, std::string_view text);

}  // namespace engine
