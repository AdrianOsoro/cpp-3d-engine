// Every kind of city block. Each function fills the whole plot it is given and stays inside it, except for the ways in
// that it cuts through the pavement.
#pragma once

#include <cstdint>

#include "metro/kit.hpp"
#include "metro/looks.hpp"

namespace metro {

// civic.cpp
void build_school(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_hospital(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_emergency(const Kit& kit, const CityLooks& looks, std::uint64_t seed);  // fire station, and police behind it
void build_library(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_worship(const Kit& kit, const CityLooks& looks, std::uint64_t seed);  // church, mosque or pagoda

// trade.cpp
void build_mall(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_car_park(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_supermarket(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_fuel_station(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_hotel(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_station(const Kit& kit, const CityLooks& looks, std::uint64_t seed);  // bus station; the railways are built elsewhere
void build_construction(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_industry(const Kit& kit, const CityLooks& looks, std::uint64_t seed);

// open.cpp
void build_plaza(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_park(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_stadium(const Kit& kit, const CityLooks& looks, std::uint64_t seed);
void build_outskirts(const Kit& kit, const CityLooks& looks, BlockUse use, std::uint64_t seed);

// Shared pieces of open ground.
enum class Sport : std::uint8_t { basketball, tennis, football };
void sports_court(const Kit& kit, int u0, int v0, int u1, int v1, Sport sport);
void playground(const Kit& kit, int u0, int v0, int u1, int v1);
// Asphalt from the plot to the street, across the pavement.
void drive_in(const Kit& kit, const CityLooks& looks, int u0, int u1);

}  // namespace metro
