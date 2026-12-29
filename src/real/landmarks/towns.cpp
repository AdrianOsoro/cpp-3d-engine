#include "real/landmarks/towns.hpp"

namespace real::built {

void dress_town_landmark(Job& j) {
    dress_geelong(j);
    dress_airport(j);
    dress_goldfields(j);
    dress_werribee(j);
}
bool build_town_landmark(Job& j) { return build_geelong_carousel(j) || build_airport(j); }
void crown_town_landmark(Job& j) {
    crown_airport(j);
    crown_goldfields(j);
    crown_werribee(j);
}

}  // namespace real::built

namespace real {

double height_by_hand(const Building& building) { return built::stately_height(building); }

}  // namespace real
