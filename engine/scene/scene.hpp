// A scene: a store of things, and what the store cannot hold of each: a number that stays the same from file to file, a name, and which model shows it. It can
// be saved as text, loaded again, and put into a Snapshot.
//
//   Scene scene(kinds, &prefabs);
//   const Thing car = scene.things().make(Pose{{3, 0, 8}}, Before{});
//   scene.add(car);                                    // from now on it is saved, and has an id
//   scene.call(car, "Großvaters Käfer");
//   scene.show(car, {.path = "cars/beetle.shape"});    // what a path means says whoever draws: SceneModels
//   scene.save("square.scene");
//   scene.load("square.scene");                        // scene.things() is another store now
//   scene.fill(snapshot, clock.part(), models);
//
// The file, one thing after another by their ids:
//
//   scene 1 last=13                                    # the version, and the highest id that was ever given: none is given twice
//   thing 7 name="Großvaters Käfer" model="cars/beetle.shape"
//     pose at=3,0,8 turn=0,0,0,1
//     before                                           # follows from other data, so only that it is there
//   thing 9 model="cars/beetle.shape" part="left door"
//     pose                                             # where it is follows from what it hangs on
//     hangs on=@7 at=0.8,0.5,0                         # @ and an id names a thing
//   thing 12 prefab=post                               # as the prefab says, but
//     glow reach=20
//     without drives
//   thing 13 prefab=post:arm root=@12                  # the part "arm" of that one
//   end                                                # without it, the file was cut off
//
// Kinds of data and fields are those of things/description.hpp. What nobody has described is not saved, nor are things that were never added. Parents and
// sizes are those of things/family.hpp; who hangs on somebody that is gone is saved as hanging on nobody, which is what Family::follow() makes of it.
//
// On purpose there are no lamps and no bodies in the files yet: the units of both are about to change, and files would outlive them.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/base/rotation.hpp"
#include "engine/render/ids.hpp"
#include "engine/things/description.hpp"
#include "engine/things/motion.hpp"
#include "engine/things/prefab.hpp"
#include "engine/things/things.hpp"

namespace engine {

class Snapshot;
struct SceneRecord;  // scene_record.hpp

enum class SceneId : std::uint64_t {};  // {}: none. A snapshot has the same number as InstanceId, so nothing else in the picture may use it

struct SceneModel {
    std::string path, part = {};  // part: only this one of it. No path: it is not seen
    friend bool operator==(const SceneModel&, const SceneModel&) = default;
};

// One mesh of a model, and where it is in the model.
struct ModelPiece {
    MeshId mesh{};
    MaterialId material{};
    Local at{};
    Vec3 size{1, 1, 1};
    bool only_shadow = false, no_shadow = false, surrounds = false;  // as in Instance
};

// What the paths mean, as a game or a viewer says. The scene itself knows no file format and no renderer.
class SceneModels {
public:
    virtual ~SceneModels() = default;
    // None: there is no such model, or not yet. Called once for each model in every fill(), and has to stay as it is until that is over. The number of a piece
    // in this list is its Instance::part, so a piece with less detail from afar takes the same place in it.
    virtual std::span<const ModelPiece> pieces(const SceneModel& model) = 0;
    // How the bones of this thing have moved, for what has any: see Instance::bones. `part` lies between two steps as in fill().
    virtual std::span<const Placement> bones(Thing /*thing*/, std::size_t /*piece*/, float /*part*/) { return {}; }
};

class Scene {
public:
    // Both have to stay, and the prefabs have to be of the same kinds (else std::logic_error). `most` things at a time. Without prefabs, whatever was made from one is saved whole.
    explicit Scene(const Descriptions& kinds, const Prefabs* prefabs = nullptr, std::size_t most = Things::kMostThings);
    ~Scene();
    Scene(Scene&&) noexcept;
    Scene& operator=(Scene&&) noexcept;

    Things& things() { return *things_; }

    // It gets the next id, or keeps the one it has. Whoever is removed from the store leaves the scene by that alone. Throws std::invalid_argument for a thing that
    // is gone, or for an id that is none or belongs to another one.
    SceneId add(Thing thing);
    void add(Thing thing, SceneId id);
    // Prefabs::make(), and all its parts are added.
    Thing make(std::string_view prefab, const Pose& at = {}, std::string_view changes = {});
    void leave(Thing thing);  // it stays in the store, but is neither saved nor shown from now on
    SceneId id_of(Thing thing) const;  // {} if it is not in the scene
    Thing find(SceneId id) const;      // Thing{} if there is none
    Thing find(std::string_view name) const;  // of several with this name the one with the lowest id
    std::vector<Thing> all() const;           // by their ids

    // For what is in the scene; else std::invalid_argument, as for what is not UTF-8.
    void call(Thing thing, std::string_view name);
    void show(Thing thing, SceneModel model);
    const std::string& name_of(Thing thing) const;
    const SceneModel& model_of(Thing thing) const;

    // Prefabs::renew(), and these are its prefabs from now on.
    void renew(const Prefabs& prefabs);

    // The same things give the same text, however they were made, and loading it and saving again gives the same bytes. Throws std::runtime_error, and says which
    // thing it is, if something could not be loaded again: a number that is not finite or beyond its limits, a ring of parents, a size that is not the same each way for
    // what carries others, a reference to a thing that is alive but not in the scene. One to a thing that is gone is saved as none.
    std::string write() const;
    // Throws std::runtime_error with `name`, the line and the reason, and NewerVersion (base/sealed_file.hpp) if a newer program wrote it. Then the scene is as it was.
    // Otherwise things() is a new store with what the text says and nothing else, and no handle of the old one means anything in it.
    void read(std::string_view text, std::string_view name = "scene");
    // The same with a file. Whenever the program or the power ends, either the old file or the new one is there, whole.
    void save(const std::filesystem::path& file) const;
    void load(const std::filesystem::path& file);

    // For after Family::follow(). Adds all that has a model and a Pose, by rising ids, so the same things give the same snapshot however they were made. `part` is 0 at the step before and 1 now: what has a
    // Before is shown on its way, and what hangs on something goes along with it and moves only as seen from there. Instance::stays is set for what
    // stands still and has no bones. Without the heap, once it has seen as many. Throws std::logic_error as Family::follow() does.
    void fill(Snapshot& into, float part, SceneModels& models);

private:
    struct Entry {
        SceneId id{};
        Thing thing;
        std::uint32_t model = 0;  // in models_
        std::string name;
    };
    struct Seen {  // of a slot of the store, where it is in the picture
        std::uint64_t fill = 0;  // in which fill() this was found
        Pose pose, was;  // the second at the step before
        Vec3 size;
        bool still = false;
    };
    struct Asked {
        std::uint64_t fill = 0;
        std::span<const ModelPiece> pieces;
    };
    static constexpr std::uint32_t kNone = 0xffffffff;

    std::uint32_t entry_of(Thing thing) const;  // kNone if it has none
    const Entry& must_be_here(Thing thing) const;
    Entry& must_be_here(Thing thing);
    void forget(std::uint32_t entry);
    std::uint32_t number_of(SceneModel model);
    void sort() const;
    std::vector<SceneRecord> records() const;
    void take(std::vector<SceneRecord>& records, std::uint64_t last);
    const Seen& see(Thing thing, float part);

    const Descriptions* kinds_;
    const Prefabs* prefabs_;
    std::unique_ptr<Things> things_;
    std::uint64_t last_ = 0;  // the highest id ever given
    std::vector<Entry> entries_;
    std::vector<std::uint32_t> of_slot_;                   // the entry of whoever has this slot, or had it
    std::unordered_map<std::uint64_t, std::uint32_t> of_id_;  // only looked up, never looped over
    mutable std::vector<std::uint32_t> by_id_;                // entries in order of their ids, if in_order_
    mutable bool in_order_ = true;
    std::vector<SceneModel> models_;  // each once; the first is none
    std::unordered_map<std::string, std::uint32_t> model_numbers_;

    // Only for fill(), and kept for their memory.
    std::uint64_t fills_ = 0;
    std::vector<Seen> seen_;
    std::vector<Asked> asked_;
    std::vector<Thing> way_;
};

}  // namespace engine
