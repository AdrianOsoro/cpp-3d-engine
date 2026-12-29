// Loads the world round the player and lets go of what is left behind, while frames keep coming.
//
// The world is cut into columns: at level 0 one is 32 x 32 metres wide and as high as the world, at level 4 it is a whole
// region of 512 metres. Every column lies inside one of the next coarser level. Two rules make sure that no hole ever shows:
//   a column is asked for only when the coarser one around it is ready, and that one stays as long as any within it;
//   a coarse column gives way only when all four within it are ready.
// So too slow a disk or processor costs detail, never ground. Only at the far edge can something be missing, and there the
// columns are asked for before they come into view.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/physics/solids.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/level_cells.hpp"
#include "engine/voxel/cell_map.hpp"

namespace engine {

inline constexpr int kRegionEdge = kSectionEdge << (kLevels - 1);  // 512 metres; a region's corner is a multiple of it

// Where the world comes from. The game writes this; see replica::RegionFolder.
class WorldSource {
public:
    virtual ~WorldSource() = default;
    // Region x, z, counted in regions, or nothing beyond the edge of the world. Called on several threads at once.
    virtual std::optional<Region> load(int x, int z) = 0;
    // How the names look, and all materials that those looks use. `names` only ever grows at its end, and what a look or a
    // material was told to be must not change. Never called twice at once.
    virtual std::vector<Look> looks_of(std::span<const std::string> names) = 0;
    virtual std::vector<Material> materials() = 0;
    // What each name is to a body that walks into it. Everything is an obstacle if the game does not say otherwise.
    virtual std::vector<Feel> feels_of(std::span<const std::string> names) { return std::vector<Feel>(names.size(), Feel::solid); }
};

struct LoadRules {
    double full_detail = 256;  // metres, as in ChooseRules
    double view = 4096;        // how far one sees
    double ahead = 6;          // seconds: what will be needed so soon is loaded now
    double spare = 48;         // metres more in every direction, for turning round
    std::size_t memory = 1'000'000'000;    // bytes of cells and meshes together. Detail gives way when they would not fit
    std::size_t upload_a_frame = 1'000'000;  // bytes of meshes handed to the painter in one frame, or one mesh if larger
    std::size_t errands = 0;                 // how many go on at once; 0 means two for each thread
};

struct LoadState {
    std::size_t columns = 0, regions = 0, under_way = 0;
    std::size_t memory = 0, most_memory = 0;  // bytes, now and at most so far
    double detail = 1;                        // below 1 the memory did not suffice and detail reaches less far
    std::size_t gaps = 0;                     // places in view where nothing could be drawn, in the last picture
    std::size_t late = 0;                     // places that were drawn more coarsely than they should be
    std::vector<std::string> problems;        // what went wrong, each region once: it stays empty, or as it was
};

class WorldLoader {
public:
    WorldLoader(WorldSource& source, Painter& painter, Errands& errands, const LoadRules& rules);
    ~WorldLoader();
    WorldLoader(const WorldLoader&) = delete;
    WorldLoader& operator=(const WorldLoader&) = delete;

    // Once in each frame: takes what has arrived, asks for what is missing, lets go of the rest. `velocity` is in metres a
    // second.
    void update(Place eye, Vec3 velocity);
    // What to draw now, nearest first.
    void choose(const Camera& camera, std::vector<DrawItem>& items);
    const LoadState& state() const { return state_; }
    // True where the world is known to have no land, not where it is only still to come. To a walker both are walls, and this
    // tells what to say about it.
    bool ends_at(Place at) const;

    // For those who walk here (see loaded_land.hpp): the regions whose single metres are in memory now, and what their cells
    // are to a body. nullptr before the first region has come.
    struct NearRegion {
        int x = 0, z = 0;
        std::shared_ptr<const LevelCells> cells;
        std::shared_ptr<const ReadyColumns> columns;  // of those cells
    };
    std::vector<NearRegion> near_regions() const;
    std::shared_ptr<const SolidTable> solids() const { return kinds_ ? kinds_->solids : nullptr; }

private:
    struct Key {
        int level = 0, x = 0, z = 0;
        friend bool operator==(const Key&, const Key&) = default;
        friend auto operator<=>(const Key&, const Key&) = default;
    };
    struct HashKey {
        std::size_t operator()(const Key& key) const {
            const std::uint64_t mixed = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(key.x)) << 32 | static_cast<std::uint32_t>(key.z)) * 0x9e3779b97f4a7c15U;
            return static_cast<std::size_t>((mixed ^ mixed >> 29) + static_cast<std::uint64_t>(key.level));
        }
    };
    // How everything known so far looks. Never changed, only replaced, so errands can go on reading an older one.
    struct Kinds {
        LookTable near, far;
        std::vector<Material> materials;
        std::shared_ptr<const SolidTable> solids;
    };
    struct SharedCells {
        std::shared_ptr<const LevelCells> cells;  // empty for a level finer than needed
        std::size_t bytes = 0;
        std::shared_ptr<const ReadyColumns> columns;  // only of level 0, for those who walk there
    };
    using RegionLevels = std::array<SharedCells, kLevels>;
    struct RegionSlot {
        RegionLevels levels;
        bool under_way = false;
        bool missing = false;           // beyond the edge of the world, or not to be loaded
        std::uint64_t try_again = 0;    // not before this frame, if it failed or was missing
        std::size_t refused = 0;        // bytes of a level for which there was no room when it came last
        int needed = kLevels;           // the finest level that this frame's columns need
        bool there() const { return levels.back().cells != nullptr; }  // at least coarsely
    };
    struct Piece {
        int y = 0;  // of the section
        MeshHandle mesh{};
    };
    struct Column {
        std::vector<Piece> pieces;
        std::size_t bytes = 0;
        bool ready = false, under_way = false;
        bool outdated = false;  // land has come up beside it since it was made. It is drawn until its new self is there
        std::uint64_t wanted_in = 0;  // the frame of the last plan that wanted it
        std::uint64_t try_again = 0;  // not before this frame, after a failure
        std::size_t refused = 0;      // bytes for which there was no room when it came last
    };
    struct Wish {
        double urgency = 0;
        Key key;
    };
    struct NewMeshes {
        Key key;
        std::vector<std::pair<int, Mesh>> meshes;  // with the section's y
        std::size_t bytes = 0;
        std::string problem;
    };
    struct NewRegion {
        Key key;
        RegionLevels levels;
        bool missing = false;
        std::string problem;
        bool for_all = false;  // the problem is not this region's: no region can do without what is missing
    };
    struct Shared;  // what errands and frames both touch

    double distance(const Key& key, Place from) const;
    double distance_soon(const Key& key) const;
    template <typename Visit>
    void each_root(Place middle, double reach, Visit visit);
    bool ready(const Key& key) const;
    bool in_view(const Key& key, const Camera& camera) const;
    bool splits(const Key& key, double distance, double spare) const;
    static std::array<Key, 4> children(const Key& key);
    static Key region_of(const Key& key);
    template <typename Visit>
    void each_region_of(const Key& key, Visit visit);
    void take_arrivals();
    void plan(const Key& key);
    void let_go();
    bool busy() const;
    void ask();
    void ask_region(const Key& key, RegionSlot& slot);
    static NewRegion load_region(Shared& shared, WorldSource& source, const Key& key, RegionLevels have, int finest);
    void ask_column(const Key& key);
    bool make_room(std::size_t bytes);
    void squeeze();
    bool may_fit(std::size_t bytes);
    std::size_t limit() const { return std::min(rules_.memory, full_at_); }
    void drop(Column& column);
    void tell(const Key& region, const std::string& problem);
    void tell_once(const std::string& problem);
    void renew_beside(const Key& region);
    bool keep_meshes(Column& column, const NewMeshes& fresh);
    void walk(const Key& key, const Camera& camera);

    WorldSource& source_;
    Painter& painter_;
    Errands& errands_;
    LoadRules rules_;
    LoadState state_;
    std::size_t full_at_ = std::numeric_limits<std::size_t>::max();  // bytes at which the painter had no more room
    std::uint64_t try_more_ = 0;                                     // the frame in which a little more is tried
    std::unique_ptr<Shared> shared_;
    std::unordered_map<Key, RegionSlot, HashKey> regions_;  // level is always 4
    std::unordered_map<Key, Column, HashKey> columns_;
    std::vector<NewMeshes> arrived_;  // waiting to be handed to the painter
    std::vector<Wish> wishes_;
    std::set<Key> told_;  // regions whose trouble has been named
    std::vector<Key> drawn_;
    std::array<Place, 3> eyes_{};  // now, and where the player will be if nothing changes
    std::vector<std::pair<float, DrawItem>> found_;
    std::vector<std::shared_ptr<const void>> rubbish_;  // freeing much memory takes milliseconds, so the next errand does it
    std::uint64_t frame_ = 0;
    std::uint64_t planned_in_ = 0;  // the frame of the last plan()
    Place planned_at_;
    bool changed_ = true;  // since then
    std::uint64_t squeezed_in_ = 0;
    std::shared_ptr<const Kinds> kinds_;
};

}  // namespace engine
