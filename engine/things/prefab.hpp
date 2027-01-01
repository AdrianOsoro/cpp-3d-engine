// Things that are made again and again: a lamp, a car with four wheels, a guard. A prefab says once what they consist of, as text that people can write
// and compare; description.hpp says which kinds of data and which fields there are.
//
//   # what comes after # is for people
//   prefab lamp
//     pose
//     glow colour=1,0.8,0.5 reach=6
//   prefab post from lamp            # all that a lamp has, but
//     glow reach=12
//     without drives
//     part arm                       # a thing of its own that is made together with it
//       pose
//       hangs on=@root at=0,3,0      # @ names a part; root is the prefab itself
//     part bulb is lamp              # a part made as another prefab says. Its own parts are called bulb/...
//       hangs on=@arm at=0.5,0,0
//
//   Prefabs prefabs(kinds, text);
//   const Thing post = prefabs.make(things, "post", {.at = {3, 0, 8}}, "glow reach=20");   // this one shines farther
//
// What one of them has that its prefab has not is found by comparing the two. So it does not matter how it came about, and when the prefab changes,
// renew() gives each its new values but for those that are its own.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/things/description.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/things.hpp"

namespace engine {

// Every thing from a prefab has this too.
struct MadeFrom {
    std::uint32_t prefab = 0, part = 0;  // numbers in the Prefabs that made it
    Thing root;
};

class Prefabs {
public:
    // `kinds` has to stay. Throws std::invalid_argument with the number of the line and what is wrong there.
    Prefabs(const Descriptions& kinds, std::string_view text);

    // Not inside a loop. Without a pose in the prefab `at` means nothing. `changes` is written as in the text above, with a new line or ; between kinds:
    // of the root, or after `part NAME` of that part. Throws std::invalid_argument if there is no such prefab or something is wrong in `changes`; then
    // nothing has been made. Whatever hangs is in its place at once. `all` gets what parts() would give, without a look through the whole store.
    Thing make(Things& things, std::string_view name, const Pose& at = {}, std::string_view changes = {}, std::vector<Thing>* all = nullptr) const;
    // Those that were made with the root and are still there, the root first.
    std::vector<Thing> parts(Things& things, Thing root) const;
    // What is not as in the prefab, as text that make() takes; without the root's pose, and without what follows from other data. Fields that name a thing
    // are left out: which one it is has no name in a text. Nothing if it was not made from a prefab.
    std::string changes(Things& things, Thing root) const;
    // Everything made with `old` belongs to these from now on: fields that were as in the old prefab get the new value, and those that were not stay. Kinds
    // of data come and go with the prefab. Parts do not: a new one is only in what is made from now on. Whose prefab is gone stays as it is, but
    // belongs to none. Not inside a loop.
    void renew(Things& things, const Prefabs& old) const;

    bool has(std::string_view name) const { return number_of(all_, name) != kNone; }
    std::vector<std::string_view> names() const;
    const Descriptions& kinds() const { return *kinds_; }

    // What a part is before anybody has changed it, for those that save only what is different: see scene/scene.hpp.
    struct Data {
        const Description* what;
        std::vector<std::byte> bytes;
    };
    struct Name {  // a field that names a part
        const Description* what;
        std::uint32_t field;
        std::string part;
        std::uint32_t number = 0;  // of the part, once all are known
    };
    struct Part {
        std::string name;
        std::vector<Data> data;
        std::vector<Name> names;
    };
    const Part* part(const MadeFrom& from) const;  // nullptr if it was not made here
    std::string_view name_of(const MadeFrom& from) const { return all_.at(from.prefab).name; }  // of the prefab
    std::optional<MadeFrom> find(std::string_view prefab, std::string_view part) const;         // without a root; "root" is the part that is the prefab itself

private:
    struct Prefab {
        std::string name;
        std::vector<Part> parts;  // the root first
    };
    class Reader;
    static constexpr std::uint32_t kNone = 0xffffffff;

    static std::uint32_t number_of(const std::vector<Prefab>& all, std::string_view name);  // kNone if there is none

    const Descriptions* kinds_;
    std::vector<Prefab> all_;
};

}  // namespace engine
