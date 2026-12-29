// The one place where parts of the living world are registered. See src/life/part.hpp.
#include "life/part.hpp"
#include "life/real_trains.hpp"
#include "life/street_life.hpp"
#include "life/statues.hpp"

std::vector<std::unique_ptr<Part>> make_parts(std::uint64_t seed) {
    std::vector<std::unique_ptr<Part>> parts;
    // parts.push_back(std::make_unique<Police>(stream_seed(seed, "police")));
    parts.push_back(std::make_unique<RealTrains>(stream_seed(seed, "trains")));
    parts.push_back(std::make_unique<StreetLife>(stream_seed(seed, "street life")));
    parts.push_back(std::make_unique<Statues>(std::filesystem::path(PROJECT_DIR) / "config/statues.csv"));
    return parts;
}
