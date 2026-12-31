// Finding a way where there are no cells: over ground of any triangles and among bodies of any shape. (ways/ is its counterpart in a world of cells.)
//
// Over the land lies a net of points, and from each one tries the eight steps to its neighbours with the size of whoever walks. That is much dearer than
// asking cells, so the net grows only where somebody searches, and keeps what it found: all of one size share one map. When something was put down or
// taken away, forget() what was there. Bodies that move are better left out by their layers; whoever meets one goes round it or asks again.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "engine/base/search.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/rigid/world/world.hpp"

namespace engine::rigid {

struct WayRules {
    WalkerRules walker{};
    float net = 0.4f;            // metres between two points: the narrowest passage is found for sure only if it is so much wider than the walker
    float farthest_fall = 2;     // metres
    float fall_costs = 1;        // so many metres one would rather walk than fall one
    Asking asking{};             // which bodies are in the way
};

struct Way {
    std::vector<Place> points;   // of the feet; the first is where it begins
    bool arrives = false;        // false: it leads as near as one gets, or as was found in time
    float costs = 0;             // metres along the net, and what is disliked besides
};

class WayMap {
public:
    explicit WayMap(const WayRules& rules = {}) : rules_(rules) {}

    // One search at a time, which may be spread over many steps. False: nobody can stand at `from`.
    bool begin(const World& world, Place from, Place to);
    // Looks at up to so many places that nobody has seen yet. Those that are known cost next to nothing: kKnown of them count as one.
    static constexpr int kKnown = 100;
    SearchEnd go_on(const World& world, std::size_t places);
    Way way(const World& world) const;  // up to now

    // All at once.
    Way find(const World& world, Place from, Place to, std::size_t most_places = 1 << 14);

    // Where the feet are after walking straight from one place to above or below the other, or nothing if one does not get there.
    std::optional<Place> walk(const World& world, Place from, Place to) const;

    void forget(Place middle, float reach);  // something changed there
    void forget() { spots_.clear(), index_.clear(); }
    std::size_t known() const { return spots_.size(); }
    std::size_t looked_at() const { return search_.looked_at(); }  // in this search

private:
    struct Key {
        std::int32_t x, z, high;  // in the net, and centimetres
        friend bool operator==(const Key&, const Key&) = default;
    };
    struct KeyHash {
        std::size_t operator()(const Key& key) const;
    };
    struct IndexHash {
        std::uint64_t operator()(std::uint32_t index) const { return index * 0x9e3779b97f4a7c15U >> 20; }
    };
    struct Step {
        std::uint32_t to;
        float costs;
    };
    struct Spot {
        Key key;
        Place at;
        std::array<Step, 8> steps;
        std::uint8_t count = 0;
        bool tried = false;
    };

    std::optional<Place> part(const World& world, Place from, Vec3 way, float deepest) const;
    std::optional<Place> settle(const World& world, Place low, float deepest) const;
    std::optional<std::uint32_t> enter(const World& world, Place from);
    bool has_room(const World& world, Place feet) const;
    bool straight(const World& world, Place from, Place to) const;
    std::uint32_t spot(Key key, Place at);
    SearchEnd look_at_one(const World& world);
    void try_steps(const World& world, std::uint32_t from);
    float guess(std::uint32_t at) const;

    WayRules rules_;
    std::vector<Spot> spots_;
    std::unordered_map<Key, std::uint32_t, KeyHash> index_;  // only asked, never gone through
    Search<std::uint32_t, IndexHash> search_;
    Place from_, to_;
    bool arrived_ = false;
    std::size_t tried_ = 0;  // places that were new
};

// Someone on such a way.
struct OnTheWay {
    std::size_t next = 1;   // the point it goes to
    float nearest = 1e9f;   // to that one, so far
    float in_vain = 0;      // seconds since it came nearer

    bool done(const Way& way) const { return next >= way.points.size(); }
    bool stuck() const { return in_vain > 2; }
};
// What it has to wish in this step to go there at `pace` metres a second. It stands when it is done.
WalkerWish wish_along(const Way& way, OnTheWay& on, const Walker& walker, float pace, float seconds);

}  // namespace engine::rigid
