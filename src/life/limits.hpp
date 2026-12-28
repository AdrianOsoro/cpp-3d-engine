// How many of everything there may be. The numbers in use come from config/life.txt.
#pragma once

#include <istream>

struct Limits {
    // Everyone counts here: strollers, people in squares, those who find their own way, and people at work.
    int people = 260, all_people = 520;
    int crowding = 100;   // hundredths of the usual number of people for each block of pavement or square
    int in_squares = 45;  // hundredths of `people`
    int roaming_people = 26, all_roaming_people = 60;
    int vehicles = 60, all_vehicles = 150;
    int parked = 30, all_parked = 70;
    int animals = 34, all_animals = 80;
    int pets = 45, all_pets = 90;
    int dog_walkers = 17;  // of a hundred who walk by, so many have a pet with them
    int ships = 8, all_ships = 16;
};

// Lines of "name number"; # starts a comment. Throws std::invalid_argument for anything else.
Limits read_limits(std::istream& in);
