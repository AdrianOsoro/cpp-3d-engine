// The one place where parts of the living world are registered. See src/life/part.hpp.
#include "life/part.hpp"
#include "life/real_trains.hpp"

std::vector<std::unique_ptr<Part>> make_parts(std::uint64_t seed) {
    std::vector<std::unique_ptr<Part>> parts;
    // parts.push_back(std::make_unique<Police>(stream_seed(seed, "police")));
    parts.push_back(std::make_unique<RealTrains>(stream_seed(seed, "trains")));
    return parts;
}
