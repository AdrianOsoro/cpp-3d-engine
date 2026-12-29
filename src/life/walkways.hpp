// Where people walk: pavements and zebra crossings, the streets of the old town, country paths and verges.
#pragma once

#include <map>
#include <optional>
#include <set>
#include <vector>

#include "life/network.hpp"

enum class Setting : std::uint8_t { city, old_town, country };

struct Walkway {
    Path path;
    Setting setting = Setting::city;
    // For a zebra crossing: the junction whose signals it obeys, and the axis of the traffic it crosses.
    int junction = -1;
    bool crossing = false;           // over a road, with signals or without
    std::optional<Spot> signals_at;  // on the real map: where its junction is, which may become known later
    bool narrow = false;             // no room to keep to one side
    double density = 0;              // people wanted for each block; 0: it follows from the place
    bool crosses_north_south = false;
    std::vector<std::pair<double, double>> over_tracks;  // here nobody stops, and nobody sets foot before a tram
    // Where one can go on from each end: a walkway, and how far along it one arrives.
    struct Link {
        int walkway;
        double at;
    };
    std::vector<Link> from_start, from_end;
    // Others that begin or end beside the middle of this one.
    struct Branch {
        double at;
        Link onto;
    };
    std::vector<Branch> branches;
};

class Walkways {
public:
    explicit Walkways(const Network& network) : network_(network) {}
    void add_region(RegionKey region);

    const std::vector<Walkway>& all() const { return walkways_; }
    // On the real map: where somebody stands who has come this far along a way and waits to cross, with so many before them.
    // Clear of all lanes and tracks; nothing if there is no such place.
    std::optional<Spot> waiting_place(int way, double along, int direction, double aside, int before_them) const;
    const std::vector<Stretch>& stretches(RegionKey region) const;  // `lane` is a walkway here

private:
    int add(Walkway way);
    void add_pavements(RegionKey region, const CitySite& site);
    void add_old_town();
    void add_country(RegionKey region);
    void add_real(RegionKey region);
    void link_ends(std::size_t first);

    const Network& network_;
    std::vector<Walkway> walkways_;
    std::map<RegionKey, std::vector<Stretch>> stretches_;
    std::set<RegionKey> regions_;
};
