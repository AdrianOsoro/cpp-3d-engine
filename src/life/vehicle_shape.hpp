// The tools for making models of vehicles from stretched blocks, and the collection they go into. Only for the files
// vehicles*.cpp.
//
// Parts are dear: each is an entity of its own. A vehicle is solid inside, so one bar that runs right through it can
// make both mirrors, both hubs of an axle, or the number plates at both ends.
#pragma once

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "life/vehicles.hpp"

namespace vehicle_blocks {

inline constexpr std::string_view kGlass = "black_concrete";      // hides that nobody sits inside
inline constexpr std::string_view kClear = "light_gray_stained_glass";
inline constexpr std::string_view kTyre = "coal_block";
inline constexpr std::string_view kDark = "gray_concrete";
inline constexpr std::string_view kBlack = "black_concrete";
inline constexpr std::string_view kSteel = "light_gray_concrete";
inline constexpr std::string_view kBright = "iron_block";
inline constexpr std::string_view kWhite = "white_concrete";
inline constexpr std::string_view kLamp = "sea_lantern";
inline constexpr std::string_view kTail = "red_concrete";
inline constexpr std::string_view kShiningLamp = "ochre_froglight", kShiningTail = "redstone_block", kShiningAmber = "orange_wool", kShiningBlue = "blue_ice";

}  // namespace vehicle_blocks

class Shape {
public:
    explicit Shape(std::string name) { model_.name = std::move(name); }

    // From one corner to the other; z points forward, x to the left, y counts from the ground.
    Shape& box(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1);
    // The same on both sides of the middle line.
    Shape& wide(std::string_view block, double width, double y0, double y1, double z0, double z1) { return box(block, -width / 2, width / 2, y0, y1, z0, z1); }
    // One box on the left, and its mirror image on the right.
    Shape& pair(std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1);
    // A box turned about its own middle: tipped forwards, leaning over to the left, or facing further to the left.
    Shape& tipped(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees);
    Shape& leaning(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees);
    Shape& facing(std::string_view block, double x, double y, double z, double width, double height, double length, double degrees);
    // A slab whose upper face runs from one line across the vehicle to another further ahead: a windscreen, a bonnet.
    struct Line {
        double z, y;
    };
    Shape& slope(std::string_view block, double x, double width, Line behind, Line ahead, double thickness, double raised = 0, double shorter = 0);
    // A bar between two places on the same side-on plane.
    Shape& bar(std::string_view block, double x, double width, Line behind, Line ahead, double thickness) { return slope(block, x, width, behind, ahead, thickness, thickness / 2); }
    // An upright plank between two places on the ground.
    Shape& plank(std::string_view block, double from_x, double from_z, double to_x, double to_z, double y0, double y1, double thickness);
    // A disc that stands along the vehicle.
    Shape& disc(std::string_view block, double x, double y, double z, double width, double diameter);
    // Both wheels of an axle: one bar reaches from the left wheel to the right one, or one sees between them.
    Shape& axle(double z, double width, double diameter, std::string_view hub = vehicle_blocks::kSteel, double hub_share = 0.46);
    Shape& open_axle(double z, double width, double diameter, double tyre, std::string_view hub = vehicle_blocks::kSteel, double hub_share = 0.46);
    // A thin wheel that one can look through.
    Shape& ring(std::string_view block, double z, double width, double diameter, double thickness, std::string_view hub);
    Shape& wheel(double x, double z, double width, double diameter, std::string_view tyre, std::string_view hub, double hub_share = 0.35, double degrees = 0);
    // A lying tube along the vehicle, and a standing one.
    Shape& tube(std::string_view block, double x, double y, double z, double diameter, double length);
    Shape& post(std::string_view block, double x, double z, double diameter, double y0, double y1);

    std::size_t size() const { return model_.parts.size(); }
    Model done() { return std::move(model_); }

private:
    Shape& turned(std::string_view block, double x, double y, double z, double width, double height, double length, int axis, double degrees);
    Model model_;
};

// Where the lamps of a vehicle are, on its left half; the right half is the same.
struct LampPlan {
    double x0, x1;               // the headlamp, from the middle line outwards
    double y0, y1, front;        // and the plane it lies in
    double back_x0, back_x1, back_y0, back_y1, back;
};

struct Paint {
    std::string_view block;
    int share = 1;  // how many of its kind have this colour
};

// People of every kind, all with these options besides their own.
std::vector<std::string> dressed(std::string_view with);

// Collects models and kinds. Equal models are kept once.
class Depot {
public:
    explicit Depot(Fleet& fleet) : fleet_(fleet) {}

    std::uint16_t add(Model model);

    template <typename Make>
    std::vector<std::uint16_t> painted(Make make, std::initializer_list<Paint> paints) {
        std::vector<std::uint16_t> looks;
        for (const Paint& paint : paints) {
            looks.insert(looks.end(), static_cast<std::size_t>(paint.share), add(make(paint.block)));
        }
        return looks;
    }
    // One open pair of doors for each look, in the same order and shares.
    template <typename Make>
    static void in_colours(std::initializer_list<Paint> paints, Make make) {
        for (const Paint& paint : paints) {
            for (int i = 0; i < paint.share; ++i) {
                make(paint.block);
            }
        }
    }

    // Lamps and doors must not share a plane with any vehicle they are laid over. Call it when all kinds are there.
    void lift_what_is_laid_over();

    // Adds a kind. Its models are moved so that the driver's seat is their own place if someone is seen sitting there.
    VehicleKind& kind(VehicleKind kind);

    // Models laid over a vehicle to change what it shows.
    void lamps(Shows& shows, const LampPlan& plan);
    void rear_lamps(Shows& shows, const LampPlan& plan);
    void flashing(Shows& shows, std::string_view block, double x0, double x1, double y0, double y1, double z0, double z1);
    void beacon(Shows& shows, double x, double y0, double y1, double z);
    void steering(Shows& shows, double half_track, double z, double width, double diameter);

private:
    Fleet& fleet_;
};

// Each adds the kinds of one family.
void add_cars(Depot& depot);
void add_vans(Depot& depot);
void add_services(Depot& depot);
void add_buses(Depot& depot);
void add_trucks(Depot& depot);
void add_two_wheelers(Depot& depot);
void add_machines(Depot& depot);
void add_farm_vehicles(Depot& depot);
void add_carts(Depot& depot);
void add_boats(Depot& depot);
void add_australians(Depot& depot);

// The front of a lorry, its engine under the seats. Its width is `width`, and its floor lies `bottom` above the ground.
struct CabPlan {
    double width, bottom, top, back, front;
};
void add_cab(Shape& shape, const CabPlan& plan, std::string_view paint);
LampPlan cab_lamps(const CabPlan& plan, double back, double back_y);

// The body of a car or van; see vehicles_cars.cpp. Heights from the ground, z from the middle of the vehicle.
struct CarPlan {
    double length, width, height;
    double sill, nose, belt;           // the lower edge, the front of the bonnet, the lower edge of the windows
    double cowl, roof_front;           // the windscreen's lower and upper end
    double roof_back, tail;            // the rear window's upper and lower end; the same if it stands upright
    double front_axle, back_axle, wheel;
    std::vector<std::pair<double, double>> windows;  // at the sides, from back to front
    double door_line;
    double cabin = 0.88;               // the roof's share of the width
    bool rear_window = true;
    std::string_view roof = {};        // in another colour
    std::string_view cladding = vehicle_blocks::kDark;
    std::string_view hub = vehicle_blocks::kSteel;
};
// Plans that emergency services share with everyone else.
const CarPlan& saloon_plan();
const CarPlan& estate_plan();
const CarPlan& suv_plan();
const CarPlan& van_plan();
const CarPlan& high_van_plan();
Shape car_shape(const std::string& name, const CarPlan& plan, std::string_view paint);
LampPlan car_lamps(const CarPlan& plan);
VehicleKind car_kind(Depot& depot, std::string name, const CarPlan& plan, double top_speed, std::uint16_t ways, std::vector<std::uint16_t> looks);
// Two in front and as many as fit in each row behind them.
std::vector<VehicleSeat> rows_of_seats(double height, double width, double first_z, double every, int rows);
