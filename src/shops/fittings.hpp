// What stands inside shops. Every room is a Kit whose front is the side the customers come in from; its row v = 0 stays free.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "metro/kit.hpp"
#include "shops/brands.hpp"

namespace shops {

using metro::Kit;
using metro::Spot;

// Words for a small sign on a wall. (x, y, z) is the free cell in front of the wall; the reader stands on the side it faces.
struct Notice {
    int x, y, z;
    Dir faces;
    std::string text;
};

struct Shop {
    Kit room;
    const Brand& brand;
    std::uint64_t seed;
    std::vector<Notice>* notices = nullptr;

    void notice(int u, int h, int v, Side faces, std::string text) const {
        if (notices != nullptr) {
            notices->push_back({room.x(u, v), room.ground() + h, room.z(u, v), room.dir(faces), std::move(text)});
        }
    }
    // A place behind a counter and the one before it. `what` tells several counters of one shop apart.
    void till(std::string_view what, int work_u, int work_v, int queue_u, int queue_v) const;
};

struct SupermarketPlan {
    int door0, door1;     // the opening in the front, in the room's own u
    int high = 7;         // the ceiling, hung there with its lights
    bool deli = true, bakery = true, special_buys = false;
    int stock = 5;        // depth of the store room behind; 0 for none
    bool ceiling = true;
};
void fit_supermarket(const Shop& shop, const SupermarketPlan& plan);

// Department and discount stores: a floor of departments on both sides of wide walks, tills by the way out.
struct FloorPlan {
    int door0, door1;
    int high = 7;
    int level = 0;       // which departments are here
    bool tills = true;
    int keep_u0 = 0, keep_v0 = 0, keep_u1 = -1, keep_v1 = -1;  // left free, for stairs
};
void fit_store(const Shop& shop, const FloorPlan& plan);
void fit_electronics(const Shop& shop, const FloorPlan& plan);

// Small shops of every trade, down to 9 wide and 8 deep. The door is in the front wall at u = door.
void fit_small(const Shop& shop, int door, int high = 6);

// Pieces that other buildings use as well.
std::string carpet_like(std::string_view block);  // the carpet of the same colour as a wool or concrete block
void hang_ceiling(const Kit& kit, int u0, int v0, int u1, int v1, int h, std::string_view panel, int every = 5);
// A block of packets, tins and boxes in the colours of one kind of goods, the same for three or so blocks in a row.
std::string_view packets(std::uint64_t seed, int kind, int along, int h);
void shelf_run(const Kit& kit, int u, int v0, int v1, int high, int kind, std::uint64_t seed);  // one deep, along v
void trolleys(const Kit& kit, int u0, int v, int count, Side along);
void fruit_stand(const Kit& kit, int u0, int v, int u1, std::uint64_t seed, Side face);  // 2 deep; rises away from `face`
void sofa_group(const Kit& kit, int u, int v, int h, std::string_view colour);
void planter(const Kit& kit, int u0, int v0, int u1, int v1, int h, std::string_view rim, std::uint64_t seed);

}  // namespace shops
