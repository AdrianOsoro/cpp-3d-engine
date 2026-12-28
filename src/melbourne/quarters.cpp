// The quarters round the central grid. What is not built yet is open ground.
#include "melbourne/quarters.hpp"

namespace melbourne {

void build_north(const Town& t) { build_library(t); }
void build_east(const Town& t) {
    build_sport(t);
    build_south(t);
}

}  // namespace melbourne
