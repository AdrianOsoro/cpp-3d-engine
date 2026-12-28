// Where people walk: pavements and zebra crossings, the streets of the old town, country paths and verges.
#pragma once

#include <map>
#include <set>
#include <vector>

#include "life/network.hpp"

enum class Setting : std::uint8_t { city, old_town, country };

struct Walkway {
    Path path;
    Setting setting = Setting::city;
    // For a zebra crossing: the junction whose signals it obeys, and the axis of the traffic it crosses.
    int junction = -1;
    bool crosses_north_south = false;
    // Where one can go on from each end: a walkway, and how far along it one arrives.
    struct Link {
        int walkway;
        double at;
    };
    std::vector<Link> from_start, from_end;
};

class Walkways {
public:
    explicit Walkways(const Network& network) : network_(network) {}
    void add_region(RegionKey region);

    const std::vector<Walkway>& all() const { return walkways_; }
    const std::vector<Stretch>& stretches(RegionKey region) const;  // `lane` is a walkway here

private:
    int add(Walkway way);
    void add_pavements(RegionKey region, const CitySite& site);
    void add_old_town();
    void add_country(RegionKey region);
    void link_ends(std::size_t first);

    const Network& network_;
    std::vector<Walkway> walkways_;
    std::map<RegionKey, std::vector<Stretch>> stretches_;
    std::set<RegionKey> regions_;
};
