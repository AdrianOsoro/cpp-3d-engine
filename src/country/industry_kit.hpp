// Parts that power stations, factories and other works share: their own coordinates, halls, tanks, pipes, stairs,
// fences, roads and standing vehicles. Places are given as u (along), y (0 is the ground block) and v (inwards).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "building/frame.hpp"
#include "core/world.hpp"
#include "country/sites.hpp"

namespace industry {

// Where the drive comes in: the middle block of the opening in a site's fence.
struct SiteGate {
    int x, z;
    Dir out;
};
SiteGate gate_of(const Site& site);
// The corner that Works::on counts from, and the side it calls the front.
SiteGate corner_of(const Site& site, bool turned);

enum class Load : std::uint8_t { box, tank, logs, bulk, flat };
enum class Roofing : std::uint8_t { flat, gable, saw_tooth, barrel };

struct HallLook {
    Mix wall, base, stripe;   // stripe runs round under the eaves
    std::string pier;         // a full block; stands one block in front of the wall
    std::string slab;         // for sills, copings and low roofs, without "_slab"
    std::string window;
    std::string roof;         // a family with a full block, stairs and a slab
    std::string floor = "smooth_stone";
    int bay = 6;
};

struct Hall {
    int u0, v0, u1, v1;  // the outer face of the walls
    int height;          // of the walls, above the ground
    Roofing roofing;
};

class Works {
public:
    Works(const Frame& frame, int length, int depth, std::uint64_t seed);
    // The whole site, with its longer side along u. `turned` puts u = 0 at the other end.
    static Works on(World& world, const Site& site, bool turned);
    // A part of this one with its own origin; `v` there runs away from `front`.
    Works part(int u, int v, Side front, int length, int depth, std::uint64_t salt) const;

    int length() const { return length_; }
    int depth() const { return depth_; }
    World& world() const { return f_.world(); }
    const Frame& frame() const { return f_; }
    std::pair<int, int> local(int x, int z) const;  // the u and v of a column in the world
    Rng rng;

    // Somewhere people must be able to walk to; the tests check that they can. `y` is where their feet are.
    void visit(int u, int y, int v) { visits.push_back({f_.x(u, v), f_.y() + y, f_.z(u, v)}); }
    std::vector<Vec3> visits;

    BlockId get(int u, int y, int v) const { return f_.get(u, y, v); }
    void set(int u, int y, int v, std::string_view state) const { f_.put(u, y, v, state); }
    void set(int u, int y, int v, const Mix& mix) const { f_.put(u, y, v, mix); }
    void set_if_air(int u, int y, int v, std::string_view state) const { f_.put_if_air(u, y, v, state); }
    std::string facing(std::string_view name, Side side, std::string_view rest = "") const { return f_.facing(name, side, rest); }
    std::string along(std::string_view name, bool in_u) const { return f_.axis(name, in_u ? Side::right : Side::back); }
    std::string stair(std::string_view family, Side up, bool top = false) const;
    void box(int u0, int y0, int v0, int u1, int y1, int v1, const Mix& mix) const;
    void box(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view state) const;
    void clear(int u0, int y0, int v0, int u1, int y1, int v1) const;
    // Only the four sides.
    void walls(int u0, int y0, int v0, int u1, int y1, int v1, const Mix& mix) const;
    void walls(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view state) const;
    void disc(double u, double v, double radius, int y, const Mix& mix) const;
    void ring(double u, double v, double radius, int y0, int y1, const Mix& mix) const;

    // Buildings.
    void hall(const Hall& hall, const HallLook& look);
    void lights_under(const Hall& hall, int every) const;
    // An opening in a hall's wall, from `at` for `width` blocks, with a striped frame. Open unless it has a shutter.
    void gateway(const Hall& hall, Side side, int at, int width, int height, bool shut = false) const;
    void door(const Hall& hall, Side side, int at, std::string_view wood = "waxed_oxidized_copper") const;
    // Steps up from the ground or a floor at `y`; the landing is on the last step's level.
    void steps(int u, int v, int y, Side up, int count, int width, std::string_view family, bool rails = true) const;
    // A floor of gratings on posts, with a rail round it where nothing stands beside it.
    void platform(int u0, int v0, int u1, int v1, int y, std::string_view slab, bool posts = true) const;
    void ladder(int u, int v, int y0, int y1, Side back) const;
    void desk(int u, int v, Side front) const;
    void shelves(int u0, int v0, int u1, int v1, int levels);
    void roof_plant(int u0, int v0, int u1, int v1, int y);  // fans, ducts and hatches on a flat roof

    // Machinery.
    void tank(double u, double v, double radius, int height, const Mix& skin, std::string_view band, std::string_view roof_slab);
    void silo(double u, double v, double radius, int height, const Mix& skin, std::string_view band) const;
    void ball(double u, double v, double radius, int foot, const Mix& skin) const;
    // A lying cylinder. Its axis lies along u or v.
    void drum(int u0, int v0, bool in_u, int size, int radius, int y, const Mix& skin, std::string_view band) const;
    // Follows the corners given as (u, y, v), one straight run at a time; feet reach down to the ground.
    void pipe(const std::vector<Vec3>& corners, std::string_view block, bool feet = true) const;
    void chimney(double u, double v, double foot, double top, int height, const Mix& skin, std::string_view band) const;
    void smoke(int u, int y, int v) const;
    // An enclosed belt on trestles, from one place to another along u or v.
    void conveyor(int u0, int y0, int v0, int u1, int y1, int v1, std::string_view cargo, bool roofed) const;
    void transformer(int u, int v) const;

    // Outside.
    void fence(std::string_view post, std::string_view mesh, int high) const;  // round the whole site
    void open_gate(const Site& site, int half) const;
    void road(int u0, int v0, int u1, int v1) const;
    void ring_road(int from, int width) const;
    void yard(int u0, int v0, int u1, int v1, const Mix& mix) const { box(u0, 0, v0, u1, 0, v1, mix); }
    void lamp(int u, int v, Side arm, int high) const;
    void heap(double u, double v, double ru, double rv, int high, const Mix& mix) const;
    void tree(int u, int v);
    void trees(int tries);  // wherever there is room on bare grass
    void meadow();  // tufts and flowers on whatever is still bare
    // Vehicles stand with their noses towards `nose`; (u, v) is the middle of the front.
    void lorry(int u, int v, Side nose, Load load, std::string_view colour);
    void car(int u, int v, Side nose, std::string_view colour) const;
    void forklift(int u, int v, Side nose) const;
    void excavator(int u, int v, Side nose) const;
    void dump_truck(int u, int v, Side nose, const Mix& load) const;
    void crate_stack(int u, int v);
    void container(int u, int y, int v, bool in_u, std::string_view colour) const;

    // Common surfaces.
    Mix concrete, asphalt, gravel, steel, rust, brick;

private:
    Frame f_;
    int length_, depth_;
};

std::string_view paint(Rng& rng);  // a strong colour, for vehicles and containers

// Where power lines leave a power station's switchyard: a post for each, and the way its wires go. They pass over the
// station's own fence.
struct Outlet {
    int x, z;
    Dir way;
};
std::array<Outlet, 2> outlets_of(const Site& power_station);

// Each returns the places in it that can be reached on foot from the gate.
std::vector<Vec3> build_power_station(World& world, const Site& site);
std::vector<Vec3> build_wind_farm(World& world, const Site& site);
std::vector<Vec3> build_solar_farm(World& world, const Site& site);
std::vector<Vec3> build_quarry(World& world, const Site& site);
std::vector<Vec3> build_factory(World& world, const Site& site);
std::vector<Vec3> build_warehouses(World& world, const Site& site);
std::vector<Vec3> build_sawmill(World& world, const Site& site);
std::vector<Vec3> build_oil_works(World& world, const Site& site);

}  // namespace industry
