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
#include <atomic>
#include <cstdint>
#include <deque>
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
#include "engine/change/changes.hpp"
#include "engine/change/world_save.hpp"
#include "engine/hands/hand_table.hpp"
#include "engine/physics/solids.hpp"
#include "engine/platform/screen.hpp"
#include "engine/view/level_cells.hpp"
#include "engine/view/relief.hpp"
#include "engine/voxel/names.hpp"
#include "engine/voxel/cell_map.hpp"

namespace engine {

inline constexpr int kRegionEdge = kSectionEdge << (kLevels - 1);  // 512 metres; a region's corner is a multiple of it

// Where the world comes from. The game writes this; see replica::RegionFolder.
class WorldSource {
public:
    virtual ~WorldSource() = default;
    // Region x, z, counted in regions, or nothing beyond the edge of the world. Called on several threads at once.
    virtual std::optional<Region> load(int x, int z) = 0;
    // What cells without anything in them are called: number 0. If it is empty, the first name of the first region is taken, and
    // before that has come no name may be asked for.
    virtual std::string name_of_empty() { return {}; }
    // How the names look, and all materials that those looks use. `names` only ever grows at its end, and what a look or a
    // material was told to be must not change. Never called twice at once.
    virtual std::vector<Look> looks_of(std::span<const std::string> names) = 0;
    virtual std::vector<Material> materials() = 0;
    virtual std::vector<Water> waters() { return {}; }  // what Material::water means
    virtual Patterns patterns(Jobs&) { return {}; }  // what Material::pattern means, made by these threads. Asked for only once, while others ask for anything else
    // What each name is to a body that walks into it. Everything is an obstacle if the game does not say otherwise.
    virtual std::vector<Feel> feels_of(std::span<const std::string> names) { return std::vector<Feel>(names.size(), Feel::solid); }
    // Names that cells with these names may get in play, such as the open door for a closed one. They get their numbers and
    // looks while the region loads, so that no frame has to wait for that later.
    virtual std::vector<std::string> may_become(std::span<const std::string>) { return {}; }
    // Which cells follow others when they change; names[i] is what number i means. nullptr if none do.
    virtual std::shared_ptr<const CellRules> rules_of(std::span<const std::string>) { return nullptr; }
    // What a player's hands can do with them. Everything can be taken and put down as it is if the game does not say otherwise.
    virtual HandTable hands_of(std::span<const std::string> names) { return plain_hands(names.size()); }
};

struct LoadRules {
    double full_detail = 256;  // metres, as in ChooseRules
    double view = 4096;        // how far one sees
    double ahead = 6;          // seconds: what will be needed so soon is loaded now
    double spare = 48;         // metres more in every direction, for turning round
    std::size_t memory = 1'000'000'000;    // bytes of cells and meshes together. Detail gives way when they would not fit
    std::size_t upload_a_frame = 1'000'000;  // bytes of meshes handed to the painter in one frame, or one mesh if larger. Four times that until everything has been there once
    std::size_t errands = 0;                 // how many go on at once; 0 means two for each thread
};

struct LoadState {
    static constexpr double kLeastDetail = 0.1;

    std::size_t columns = 0, regions = 0, under_way = 0;
    std::size_t waiting = 0;                  // columns that are made and wait until the painter may take them
    std::size_t memory = 0, most_memory = 0;  // bytes, now and at most so far
    double detail = 1;                        // below 1 the memory did not suffice and detail reaches less far
    std::size_t gaps = 0;                     // places in view where nothing could be drawn, in the last picture. Where there is no land, or it cannot be read, is none
    std::size_t late = 0;                     // places that were drawn more coarsely than they should be
    std::size_t given_up = 0;                 // errands so far that did nothing, because the eye had left before they began
    std::size_t remaking = 0;                 // changes of the land that the picture does not show yet
    std::vector<std::string> problems;        // what went wrong, each region once: it stays empty, or as it was

    // While the eye stays where it is and nobody changes the land, the picture will not get better than this. Right after choose().
    // Remakes are errands of their own, which under_way does not count. With no room even for the least detail, gaps and coarse
    // places stay for ever, so they are not waited for then. The coarser levels of changed land follow a few seconds later.
    bool all_there() const { return under_way == 0 && waiting == 0 && remaking == 0 && ((gaps == 0 && late == 0) || detail <= kLeastDetail); }
};

class WorldLoader {
public:
    // With a save, each region gets the changes that were saved of it, and LandChanges notes new ones there.
    WorldLoader(WorldSource& source, Painter& painter, Errands& errands, const LoadRules& rules, WorldSave* save = nullptr);
    ~WorldLoader();
    WorldLoader(const WorldLoader&) = delete;
    WorldLoader& operator=(const WorldLoader&) = delete;

    // Once in each frame: takes what has arrived, asks for what is missing, lets go of the rest. `velocity` is in metres a
    // second.
    void update(Place eye, Vec3 velocity);
    // What to draw now, nearest first.
    void choose(const Camera& camera, std::vector<DrawItem>& items);
    // What may throw a shadow: all columns round the eye of the last choose(), seen or not. In `coarser`, those that lie wholly
    // within `coarse_within` metres of it are taken from a coarser level. False if both lists are still right as they were made
    // last time: they are long, and land comes and goes only now and then.
    bool casters(double coarse_within, std::vector<DrawItem>& items, std::vector<DrawItem>& coarser);
    void forget_casters() { casters_for_.reset(); }  // the next time they are made anew in any case
    void see(double metres);  // another view distance from now on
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
    void near_regions(std::vector<NearRegion>& out) const;  // instead of what was in `out`: whoever keeps it asks for no memory
    std::shared_ptr<const SolidTable> solids() const { return kinds_ ? kinds_->solids : nullptr; }

    // For those who look at how the land comes (see land_borders.hpp): every region and every column of sections that is wanted
    // now. `coming` means that the picture still waits for it.
    struct LandPart {
        int level = 0;
        Int3 low, high;       // metres. Both heights are 0 while nobody knows how high it is
        bool coming = false;
    };
    void list_parts(std::vector<LandPart>& regions, std::vector<LandPart>& columns) const;

    // For those who change the land (see land_changes.hpp). The names of all numbers in all cells: a number asked for here has
    // its looks a few frames later; in the picture it appears together with them. Better is WorldSource::may_become().
    Names& names() { return *names_; }
    bool knows(CellId id) const { return kinds_ && id < kinds_->names; }  // whether its looks are there
    // How this number looks, for whoever makes meshes of their own with the land's materials; nullptr as long as that is not known.
    // It holds until the next update().
    const LookTable* looks_of(CellId id) const { return knows(id) ? &kinds_->near : nullptr; }
    // All looks known now, for errands: they may go on reading them. nullptr before there are any.
    std::shared_ptr<const LookTable> looks() const { return kinds_ ? std::shared_ptr<const LookTable>(kinds_, &kinds_->near) : nullptr; }
    WorldSave* save() const { return save_; }
    std::shared_ptr<const CellRules> rules() const { return kinds_ ? kinds_->rules : nullptr; }
    std::shared_ptr<const HandTable> hands() const { return kinds_ ? kinds_->hands : nullptr; }
    // The section of single metres at a place, air over the top of a region, or nullptr where those are not in memory.
    const PackedSection* near_section(Int3 place) const;
    // New cells for sections that near_section() knows. near_regions() has them when this returns. Their meshes, and those of
    // the neighbours that they touch, are made anew in urgent errands and appear in the picture all together. The coarser
    // levels follow when nothing has changed for a while.
    void replace(std::span<const NewSection> sections);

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
        std::vector<Water> waters;
        std::shared_ptr<const SolidTable> solids;
        std::shared_ptr<const CellRules> rules;
        std::shared_ptr<const HandTable> hands;
        std::size_t names = 0;  // how many it was made for
    };
    struct SharedCells {
        std::shared_ptr<const LevelCells> cells;  // empty for a level finer than needed
        std::size_t bytes = 0;
        std::shared_ptr<const ReadyColumns> columns;  // only of level 0, for those who walk there
    };
    using RegionLevels = std::array<SharedCells, kLevels>;
    // `given_up`: nobody needs what the errand under way would bring. The frame says so, or takes it back; the errand looks once, before it
    // begins. It may, for a region or column stays where it is until its errand's result has been taken in.
    struct RegionSlot {
        RegionLevels levels;
        bool under_way = false;
        std::atomic<bool> given_up = false;
        bool missing = false;           // beyond the edge of the world, or not to be loaded
        std::uint64_t try_again = 0;    // not before this frame, if it failed or was missing
        std::size_t refused = 0;        // bytes of a level for which there was no room when it came last
        int needed = kLevels;           // the finest level that this frame's columns need
        bool there() const { return levels.back().cells != nullptr; }  // at least coarsely
        // Sections of level 0 that were changed and that the coarser levels do not show yet. Until they do, the region stays.
        std::vector<Int3> stale;
        std::uint64_t stale_since = 0, changed_in = 0;  // frames
        std::uint64_t settle_from = 0;                  // not before this frame, after a failure
        bool settling = false;                          // an errand works on it
        bool busy() const { return under_way || settling || !stale.empty(); }
    };
    struct Piece {
        int y = 0;  // of the section
        MeshHandle mesh{};
        std::size_t bytes = 0;
    };
    struct Column {
        std::vector<Piece> pieces;
        std::size_t bytes = 0;
        bool ready = false, under_way = false;
        std::atomic<bool> given_up = false;
        bool outdated = false;  // land has come up beside it since it was made. It is drawn until its new self is there
        std::uint64_t wanted_in = 0;  // the frame of the last plan that wanted it
        std::uint64_t try_again = 0;  // not before this frame, after a failure
        std::size_t refused = 0;      // bytes for which there was no room when it came last
        std::uint64_t remakes_before = 0;  // how many remakes had begun when its cells were taken: it needs only later ones
        std::uint64_t remakes_asked = 0;   // the same for the meshes on their way
        std::vector<int> changed;          // sections that were changed while its meshes were on their way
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
        bool all_known = true;  // as in Remake
        bool given_up = false;
    };
    struct NewRegion {
        Key key;
        RegionLevels levels;
        bool missing = false;
        std::string problem;
        bool for_all = false;  // the problem is not this region's: no region can do without what is missing
        bool given_up = false;
    };
    // Meshes to be made anew because cells have changed. All of one remake appear in the same picture, or for a frame one
    // would look through the ground where a cell at the border of two sections was taken.
    struct MeshWork {
        Key key;
        int y = 0;
        std::array<PackedSection, kBlock> block;  // see level_cells.hpp
        std::shared_ptr<const WaterTops> waters;
    };
    struct Remade {
        Key key;
        int y = 0;
        Mesh mesh;
    };
    struct Remake {
        std::uint64_t number = 0;
        std::size_t errands_left = 0;
        std::vector<Remade> meshes;
        std::vector<std::pair<Key, int>> wanted;  // the sections, by their y
        bool failed = false;
        bool all_known = true;  // false: the looks of some name could not be had, and its cells look like nothing
    };
    struct RemadePart {
        std::uint64_t number = 0;
        std::vector<Remade> meshes;
        std::string problem;  // if there is one, the meshes are empty
        bool all_known = true;
    };
    struct Settled {  // the coarser levels of a region after changes
        Key key;
        RegionLevels levels;                           // only those that are new
        std::array<std::vector<Int3>, kLevels> places;  // the sections that differ
        std::vector<Int3> stale;                        // to be done once more, because of a problem or of unknown looks
        std::string problem;
    };
    struct Shared;  // what errands and frames both touch

    // world_loader_parts.hpp says which file does what.
    double distance(const Key& key, Place from) const;
    static Key region_of(const Key& key);
    static std::array<Key, 4> children(const Key& key);
    bool splits(const Key& key, double distance, double spare) const;
    template <typename Visit>
    void each_region_of(const Key& key, Visit visit);
    template <typename Visit>
    void each_root(Place middle, double reach, Visit visit);

    // world_loader.cpp
    void tell(const Key& region, const std::string& problem);
    void tell_once(const std::string& problem);
    PackedSection cells_at(int level, Int3 place) const;

    // world_loader_plan.cpp
    double distance_soon(const Key& key) const;
    double turned_away(const Key& key) const;
    void plan_all(Place eye, Vec3 velocity);
    void plan(const Key& key);
    void let_go();

    // world_loader_errands.cpp
    using CellsBeside = std::array<std::shared_ptr<const LevelCells>, 9>;  // x fastest, then z, each from -1 to 1
    bool busy() const;
    void ask();
    void ask_region(const Key& key, RegionSlot& slot);
    static NewRegion load_region(Shared& shared, WorldSource& source, WorldSave* save, const Key& key, RegionLevels have, int finest);
    void ask_column(const Key& key);
    static NewMeshes mesh_column(Shared& shared, WorldSource& source, const std::shared_ptr<const Kinds>& known, std::size_t names, const Key& key, const LevelCells& own, const CellsBeside& beside);

    // world_loader_arrivals.cpp
    void take_arrivals();
    std::vector<NewRegion> collect();
    void take_region(NewRegion& fresh);
    void take_meshes();
    bool keep_meshes(Column& column, const NewMeshes& fresh);
    void renew_beside(const Key& region);

    // world_loader_memory.cpp
    std::size_t limit() const { return std::min(rules_.memory, full_at_); }
    bool make_room(std::size_t bytes);
    bool may_fit(std::size_t bytes);
    void squeeze();
    void painter_is_full(const NoRoom& full);
    void try_for_more(Place eye);
    void drop(Column& column);

    // world_loader_kinds.cpp
    static std::shared_ptr<const Kinds> make_kinds(Shared& shared, WorldSource& source, std::size_t needed);
    static std::shared_ptr<const Kinds> kinds_for(Shared& shared, WorldSource& source, std::shared_ptr<const Kinds> known, std::size_t names);
    void ask_kinds();
    static void make_patterns(Shared& shared, WorldSource& source);
    void take_kinds();

    // world_loader_changes.cpp
    static void put_cells(SharedCells& cells, std::span<const NewSection> sections);
    void remake(int level, std::span<const NewSection> sections);
    void send_remake(std::vector<std::pair<Key, int>> meshes);
    static RemadePart mesh_again(Shared& shared, WorldSource& source, const std::shared_ptr<const Kinds>& known, std::size_t names, std::uint64_t number, std::span<const MeshWork> work);
    std::size_t take_remakes();
    void show_remade(Remade& fresh);
    void renew_later(Column& column, std::uint64_t frames);

    // world_loader_settle.cpp
    void settle_all();
    void take_settled(Settled& fresh);
    void ask_settled(const Key& key, RegionSlot& slot);
    static Settled settle(const RegionLevels& have, std::span<const Int3> stale, const LookTable& far, const Key& key);

    // world_loader_choose.cpp
    // The land that could be drawn, as a tree in one row: a picture only goes along it and searches for nothing. First the regions round the
    // eye, and of each column the four finer ones within it side by side.
    struct Node {
        Key key;
        const Column* column = nullptr;  // nullptr: it is not there yet
        std::uint32_t parts = 0;         // where the finer ones begin; 0 if not all four are ready
    };
    struct Standing {  // a column that is drawn from here, seen or not
        Key key;
        std::size_t first, count;  // of pieces_
    };
    struct RegionsRound {
        int west = 0, north = 0, east = 0, south = 0;
        friend bool operator==(const RegionsRound&, const RegionsRound&) = default;
    };
    void grow_tree();
    void walk(const Node& node, const Sight& sight);
    bool in_view(const Key& key, const Sight& sight) const;
    void list_drawn();
    static void put(const Key& key, std::span<const Piece> pieces, std::uint8_t skirts, std::vector<DrawItem>& to);
    void find_skirts();

    WorldSource& source_;
    Painter& painter_;
    Errands& errands_;
    LoadRules rules_;
    WorldSave* save_;
    LoadState state_;
    std::size_t full_at_ = std::numeric_limits<std::size_t>::max();  // bytes at which the painter had no more room
    std::uint64_t try_more_ = 0;                                     // the frame in which a little more is tried
    std::unique_ptr<Shared> shared_;
    std::unordered_map<Key, RegionSlot, HashKey> regions_;  // level is always 4
    std::unordered_map<Key, Column, HashKey> columns_;
    std::vector<NewMeshes> arrived_;  // waiting to be handed to the painter
    std::vector<Wish> wishes_;
    std::set<Key> told_;  // regions whose trouble has been named
    std::vector<Node> tree_;
    std::size_t roots_ = 0;
    RegionsRound round_;
    bool tree_is_old_ = true;  // a column has come, gone or got other meshes
    std::vector<std::uint32_t> walked_, walked_before_;  // places in tree_ of what is drawn from here, and from where the eye was in the last picture
    std::vector<Key> drawn_, drawn_before_;  // sorted
    std::uint64_t drawn_changes_ = 0;   // how often they have become others
    std::vector<std::uint8_t> skirts_;  // and of each a bit for each side where it has no neighbour of the same level
    std::vector<Standing> standing_;    // and of each where its pieces lie here
    std::vector<DrawItem> pieces_;
    Place drawn_from_;
    std::vector<Key> coarse_casters_;
    std::uint64_t mesh_changes_ = 0;  // how often a column has got other meshes, or lost them
    struct CastersFor {               // what the last lists of casters were made for
        std::uint64_t drawn_changes, mesh_changes;
        double coarse_within;
        Place eye;
    };
    std::optional<CastersFor> casters_for_;
    std::array<Place, 3> eyes_{};  // now, and where the player will be if nothing changes
    std::vector<std::uint64_t> found_;  // what is seen: its distance, and below that its place in pieces_
    std::vector<std::shared_ptr<const void>> rubbish_;  // freeing much memory takes milliseconds, so the next errand does it
    std::unique_ptr<Names> names_ = std::make_unique<Names>();
    std::deque<Remake> remakes_;       // in order; one is shown only after all before it
    std::uint64_t remakes_begun_ = 0;
    std::uint64_t frame_ = 0;
    std::uint64_t planned_in_ = 0;  // the frame of the last plan()
    Place planned_at_;
    bool changed_ = true;  // since then
    std::uint64_t squeezed_in_ = 0;
    // Each time that more detail was tried and did not fit, the next try waits twice as long, or a loader that stands still would
    // go on loading and letting go of the same for ever. Somewhere else it may fit again.
    std::uint64_t grow_after_ = 0;  // frames
    bool grew_ = false;             // more detail is being tried
    Place squeezed_at_;
    Vec3 looks_{};  // where the last choose() looked, as seen from above; 0 before that
    std::size_t names_in_play_ = 0;     // the kinds have to know so many names to show all that was changed
    std::size_t kinds_asked_for_ = 0;   // names
    std::shared_ptr<const Kinds> kinds_;
    bool has_patterns_ = false;  // the painter
    bool fills_ = true;          // not everything has been there yet
};

}  // namespace engine
