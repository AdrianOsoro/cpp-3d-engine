#include "life/addresses.hpp"

#include <cmath>

#include "metro/layout.hpp"

namespace services {

const std::vector<Address>& Addresses::in_region(const Network& network, RegionKey region) {
    const auto [entry, is_new] = known_.try_emplace(region);
    std::vector<Address>& out = entry->second;
    const auto site = network.atlas().city(region.first, region.second);
    if (!is_new || !site || Network::is_old_town(region)) {
        return out;
    }
    for (const metro::CityBlock& block : metro::city_blocks(*site, network.atlas().seed())) {
        const metro::Plot& p = block.plot;
        const Spot middle{(p.x0 + p.x1 + 1) / 2.0, site->ground + 1.0, (p.z0 + p.z1 + 1) / 2.0};
        const double reach = (p.x1 - p.x0 + 1) / 2.0;
        const auto add = [&](Place place) { out.push_back({place, middle, reach}); };
        switch (block.use) {
            case metro::BlockUse::emergency:
                add(Place::fire_station);
                add(Place::police_station);
                break;
            case metro::BlockUse::hospital: add(Place::hospital); break;
            case metro::BlockUse::school: add(Place::school); break;
            case metro::BlockUse::park: add(Place::park); break;
            default: break;
        }
    }
    return out;
}

std::optional<Address> Addresses::nearest(const Network& network, Place place, const Spot& to) {
    std::optional<Address> best;
    for (const Address& a : in_region(network, region_of(to.x, to.z))) {
        if (a.place == place && (!best || std::hypot(a.at.x - to.x, a.at.z - to.z) < std::hypot(best->at.x - to.x, best->at.z - to.z))) {
            best = a;
        }
    }
    return best;
}

}  // namespace services
