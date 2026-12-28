// Rivers and lakes outside the cities. Every answer depends only on the seed and the place asked about: each river takes
// the cheapest way to the sea over a net of points, so two that meet run on together, and regions built at different
// times agree. Water lies in level reaches; where one reach meets a lower one there is a fall of at least two blocks.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nature {

struct Water {
    double out;  // distance beyond the water's edge; negative in it
    int level;   // height of the highest block of water
    bool still;  // a lake or pond
    double half_width;
};

// One level stretch of a river, for those who want to walk along it.
struct Reach {
    static constexpr std::size_t kPoints = 6;
    std::array<double, kPoints> x, z;  // downstream
    double half_from, half_to;
    int level;
    int next_level;
};

class Rivers {
public:
    using Ground = std::function<double(double, double)>;
    using Closed = std::function<bool(double, double)>;
    // `ground` is the land without rivers; no water comes where `closed` says so.
    Rivers(std::uint64_t seed, Ground ground, Closed closed);

    // The nearest water, if there is any within its valley's reach.
    std::optional<Water> near(double x, double z) const;
    // The land with its river beds, valleys and banks. Where it lies below the level of water it is in, it is wet.
    double carve(double x, double z, double land) const;
    // Every reach with its middle within this rectangle, in an order that is always the same.
    std::vector<Reach> reaches(double x0, double z0, double x1, double z1) const;
    // For the capital's river, which starts beyond the capital's edge.
    void add_fixed(const Reach& reach, double pool_radius);

private:
    using Key = std::uint64_t;
    static constexpr int kSides = 24;
    struct Piece : Reach {
        double low_x, low_z, high_x, high_z;
    };
    struct Lake {
        double x, z, reach;
        int level;
        std::array<double, kSides> radius;
    };
    struct Node {
        double x, z, height;
        bool closed;
    };
    struct Way {
        Key next;
        std::int64_t cost;
    };
    struct Cell {
        std::vector<std::size_t> pieces, lakes;
    };

    const Node& node(int i, int k) const;
    bool find_way(int i, int k) const;
    void add_river(int cell_x, int cell_z) const;
    void add_pond(int cell_x, int cell_z) const;
    void add_piece(Key from, Key at, const Piece& piece) const;
    void add_lake(const Lake& lake) const;
    Lake outline(double x, double z, int level, double least, double most, bool& closed) const;
    void prepare(double x, double z) const;
    void prepare_rivers(int area_x, int area_z) const;
    const Cell* cell_at(double x, double z) const;
    template <typename Visit>
    void visit_near(double x, double z, Visit visit) const;

    std::uint64_t seed_;
    Ground ground_;
    Closed closed_;
    // Remembered answers; they never change what is returned.
    mutable std::unordered_map<Key, Node> nodes_;
    mutable std::unordered_map<Key, Way> ways_;
    mutable std::unordered_set<Key> sources_done_, ponds_done_, rivers_ready_, ready_;
    mutable std::unordered_map<Key, std::size_t> piece_at_;
    mutable std::unordered_set<Key> flooded_;
    mutable std::vector<Piece> pieces_;
    mutable std::vector<Lake> lakes_;
    mutable std::unordered_map<Key, Cell> cells_;
};

}  // namespace nature
