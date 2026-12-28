#include "life/limits.hpp"

#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

Limits read_limits(std::istream& in) {
    Limits limits;
    const std::map<std::string, int*> names{
        {"people_near", &limits.people},          {"people_all", &limits.all_people},           {"people_in_squares", &limits.in_squares}, {"crowding", &limits.crowding},
        {"pathfinders_near", &limits.roaming_people}, {"pathfinders_all", &limits.all_roaming_people}, {"vehicles_near", &limits.vehicles},
        {"vehicles_all", &limits.all_vehicles},   {"parked_near", &limits.parked},              {"parked_all", &limits.all_parked},
        {"animals_near", &limits.animals},        {"animals_all", &limits.all_animals},         {"ships_near", &limits.ships},
        {"pets_near", &limits.pets},              {"pets_all", &limits.all_pets},             {"dog_walkers", &limits.dog_walkers},
        {"ships_all", &limits.all_ships},
    };
    for (std::string line; std::getline(in, line);) {
        std::istringstream words(line.substr(0, line.find('#')));
        std::string name, rest;
        int number = 0;
        if (!(words >> name)) {
            continue;
        }
        const auto known = names.find(name);
        if (known == names.end() || !(words >> number) || number < 0 || number > 2000 || words >> rest) {
            throw std::invalid_argument("cannot use this line about limits: " + line);
        }
        *known->second = number;
    }
    return limits;
}
