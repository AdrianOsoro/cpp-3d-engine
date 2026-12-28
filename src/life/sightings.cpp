#include "life/sightings.hpp"

#include <algorithm>
#include <array>
#include <iterator>

namespace {

// When a kind is about.
enum class Hours : std::uint8_t { always, commuters, work, early, school, leisure, night };

struct Sighting {
    std::string_view kind;
    Hours hours;
    std::array<double, kAreas> in;  // centre, suburb, freeway, country, farm, port, building site, old town, water
    double parks = 0;
};

using enum Hours;
constexpr std::array kTable{
    //                                          centre suburb freeway country farm port site old water   parks
    Sighting{"saloon", commuters,               {20, 22, 22, 18, 4, 8, 3, 0, 0}, 6},
    Sighting{"small saloon", commuters,         {10, 14, 10, 10, 3, 5, 1, 0, 0}, 4},
    Sighting{"large saloon", commuters,         {8, 6, 11, 5, 0, 3, 1, 0, 0}, 2},
    Sighting{"hatchback", commuters,            {16, 22, 14, 15, 4, 6, 2, 0, 0}, 6},
    Sighting{"city car", commuters,             {10, 8, 2, 3, 0, 1, 0, 0, 0}, 3},
    Sighting{"estate car", commuters,           {7, 11, 11, 10, 5, 3, 2, 0, 0}, 3},
    Sighting{"people carrier", school,          {5, 11, 8, 6, 2, 1, 0, 0, 0}, 3},
    Sighting{"coupe", leisure,                  {4, 4, 5, 3, 0, 0, 0, 0, 0}, 1},
    Sighting{"sports car", leisure,             {3, 2, 4, 2, 0, 0, 0, 0, 0}, 1},
    Sighting{"convertible", leisure,            {3, 3, 2, 4, 0, 0, 0, 0, 0}},
    Sighting{"limousine", night,                {1.2, 0.2, 0.4, 0, 0, 0, 0, 0, 0}},
    Sighting{"old saloon", leisure,             {0.8, 0.8, 0.3, 1.5, 0.5, 0, 0, 0, 0}, 0.4},
    Sighting{"vintage car", leisure,            {0.4, 0.3, 0, 0.8, 0, 0, 0, 0, 0}},
    Sighting{"compact suv", commuters,          {11, 14, 12, 11, 3, 3, 1, 0, 0}, 4},
    Sighting{"suv", commuters,                  {7, 10, 10, 11, 7, 3, 3, 0, 0}, 3},
    Sighting{"large suv", commuters,            {4, 6, 7, 6, 5, 2, 3, 0, 0}, 2},
    Sighting{"off-roader", always,              {1, 2, 1.5, 6, 12, 1, 4, 0, 0}, 1},
    Sighting{"taxi", night,                     {15, 5, 3, 0.5, 0, 1, 0, 0, 0}},

    Sighting{"van", work,                       {8, 7, 8, 6, 3, 10, 12, 0, 0}, 1},
    Sighting{"small van", work,                 {6, 6, 4, 5, 3, 5, 6, 0, 0}, 1},
    Sighting{"delivery van", early,             {8, 8, 5, 3, 1, 5, 1, 0, 0}},
    Sighting{"passenger van", always,           {3, 3, 4, 3, 0, 3, 2, 0, 0}, 1},
    Sighting{"camper van", leisure,             {0.7, 1, 2, 4, 0.5, 0.5, 0, 0, 0}, 0.4},
    Sighting{"motorhome", leisure,              {0, 0.5, 2, 3, 0, 0.5, 0, 0, 0}},
    Sighting{"ice cream van", leisure,          {1.5, 2.5, 0, 0, 0, 0.5, 0, 0, 0}},
    Sighting{"food truck", leisure,             {1.5, 0.5, 0, 0, 0, 1, 1, 0, 0}},
    Sighting{"pickup", work,                    {3, 5, 5, 9, 16, 4, 14, 0, 0}, 1},
    Sighting{"double cab pickup", work,         {2, 4, 5, 7, 10, 4, 12, 0, 0}, 1},

    // Australia
    Sighting{"tray ute", work,                  {4, 7, 6, 10, 16, 5, 18, 0, 0}, 2},
    Sighting{"canopy ute", work,                {4, 7, 6, 6, 4, 3, 14, 0, 0}, 2},
    Sighting{"ute with trailer", work,          {0.7, 2.5, 1.5, 2, 4, 0.5, 5, 0, 0}},
    Sighting{"touring four-wheel drive", leisure, {2.5, 5, 5, 9, 7, 1, 1, 0, 0}, 2},
    Sighting{"four-wheel drive with caravan", leisure, {0, 0, 2.5, 3, 0, 0, 0, 0, 0}},
    Sighting{"four-wheel drive with boat", leisure, {0, 0, 1, 1.5, 0, 0.5, 0, 0, 0}},
    Sighting{"coffee van", early,               {1.5, 1, 0, 0, 0, 0.3, 1, 0, 0}},
    Sighting{"country fire tanker", always,     {0, 0.1, 0.15, 0.6, 0.6, 0, 0, 0, 0}},
    Sighting{"council rubbish truck", early,    {1.5, 3.5, 0, 0.6, 0, 0, 0, 0, 0}},
    Sighting{"road train", always,              {0, 0, 2, 0, 0, 5, 0, 0, 0}},

    Sighting{"police car", always,              {3, 2, 2.5, 1.5, 0.2, 1, 0, 0, 0}},
    Sighting{"police van", always,              {1, 0.5, 0.5, 0.2, 0, 0.5, 0, 0, 0}},
    Sighting{"ambulance", always,               {1.5, 1.2, 1, 0.8, 0, 0.2, 0.1, 0, 0}},
    Sighting{"box ambulance", always,           {0.7, 0.7, 0.5, 0.5, 0, 0, 0, 0, 0}},
    Sighting{"doctor's car", always,            {0.4, 0.5, 0.4, 0.4, 0, 0, 0, 0, 0}},
    Sighting{"fire engine", always,             {0.8, 0.5, 0.3, 0.4, 0, 0.3, 0, 0, 0}},
    Sighting{"ladder engine", always,           {0.4, 0.1, 0.1, 0, 0, 0.1, 0, 0, 0}},
    Sighting{"fire chief's car", always,        {0.3, 0.3, 0.2, 0.2, 0, 0.1, 0, 0, 0}},

    Sighting{"bus", commuters,                  {8, 5, 0.5, 2, 0, 1, 0, 0, 0}},
    Sighting{"articulated bus", commuters,      {4, 1, 0, 0, 0, 0, 0, 0, 0}},
    Sighting{"double-decker bus", commuters,    {3, 1.5, 0, 0.5, 0, 0, 0, 0, 0}},
    Sighting{"school bus", school,              {1, 3, 0.8, 3, 0, 0, 0, 0, 0}},
    Sighting{"minibus", always,                 {2.5, 3, 2, 3, 0, 1, 0, 0, 0}},
    Sighting{"coach", always,                   {2, 0.5, 4, 0, 0, 1, 0, 0, 0}},

    Sighting{"box truck", early,                {4, 3, 5, 3, 1, 8, 5, 0, 0}},
    Sighting{"refrigerated truck", early,       {2, 1, 3, 1.5, 1, 8, 0, 0, 0}},
    Sighting{"flatbed truck", work,             {1, 1.5, 2, 3, 3, 4, 12, 0, 0}},
    Sighting{"tipper", work,                    {1.5, 1.5, 2, 3, 2, 3, 20, 0, 0}},
    Sighting{"concrete mixer", work,            {1.5, 1.5, 1, 1, 0, 1, 14, 0, 0}},
    Sighting{"crane truck", work,               {0.5, 0.2, 0.4, 0.3, 0, 3, 5, 0, 0}},
    Sighting{"rubbish truck", early,            {2, 3, 0, 0.8, 0, 0.5, 0, 0, 0}},
    Sighting{"tow truck", always,               {0.7, 0.7, 1.2, 0.8, 0, 0.3, 0, 0, 0}},
    Sighting{"tank truck", early,               {0.8, 1, 2, 2.5, 4, 3, 1, 0, 0}},
    Sighting{"street sweeper", early,           {1.2, 0.5, 0, 0, 0, 0.5, 0, 0, 0}},
    Sighting{"lorry", always,                   {0, 0, 11, 0, 0, 20, 3, 0, 0}},
    Sighting{"container lorry", always,         {0, 0, 6, 0, 0, 40, 0, 0, 0}},
    Sighting{"tanker", always,                  {0, 0, 4, 0, 0, 8, 0, 0, 0}},
    Sighting{"logging truck", work,             {0, 0, 1.5, 0, 0, 3, 0, 0, 0}},
    Sighting{"car transporter", work,           {0, 0, 1.5, 0, 0, 6, 0, 0, 0}},
    Sighting{"tipping lorry", work,             {0, 0, 2.5, 0, 0, 5, 8, 0, 0}},

    Sighting{"motorcycle", leisure,             {4, 3, 4, 5, 1, 1, 0, 0, 0}},
    Sighting{"sports motorcycle", leisure,      {2, 1.5, 3, 3, 0, 0, 0, 0, 0}},
    Sighting{"touring motorcycle", leisure,     {1.5, 1, 3, 4, 0, 0, 0, 0, 0}},
    Sighting{"police motorcycle", always,       {1, 0.4, 0.8, 0.4, 0, 0, 0, 0, 0}},
    Sighting{"scooter", commuters,              {7, 5, 0, 1.5, 0, 1, 0, 0, 0}},
    Sighting{"delivery scooter", night,         {4, 2, 0, 0, 0, 0, 0, 0, 0}},
    Sighting{"bicycle", commuters,              {8, 9, 0, 6, 5, 1, 0, 0, 0}},
    Sighting{"cargo bicycle", school,           {2, 2.5, 0, 0, 0, 0, 0, 0, 0}},
    Sighting{"quad bike", leisure,              {0, 0, 0, 0.7, 6, 0, 0, 0, 0}},

    Sighting{"excavator", work,                 {0, 0, 0, 0, 0, 1, 20, 0, 0}},
    Sighting{"excavator at work", work,         {0, 0, 0, 0, 0, 0, 16, 0, 0}},
    Sighting{"backhoe loader", work,            {0, 0, 0, 1, 2, 1, 10, 0, 0}},
    Sighting{"wheel loader", work,              {0, 0, 0, 0, 2, 5, 10, 0, 0}},
    Sighting{"bulldozer", work,                 {0, 0, 0, 0, 0, 0, 8, 0, 0}},
    Sighting{"road roller", work,               {0, 0, 0, 0, 0, 0, 6, 0, 0}},
    Sighting{"dumper", work,                    {0, 0, 0, 0, 0, 1, 8, 0, 0}},
    Sighting{"forklift", work,                  {0, 0, 0, 0, 1, 20, 6, 0, 0}},
    Sighting{"lifting platform", work,          {0, 0, 0, 0, 0, 2, 6, 0, 0}},

    Sighting{"tractor", work,                   {0, 0, 0, 3, 14, 0, 0, 0, 0}},
    Sighting{"tractor with trailer", work,      {0, 0, 0, 3, 14, 0, 0, 0, 0}},
    Sighting{"tractor with plough", work,       {0, 0, 0, 1, 7, 0, 0, 0, 0}},
    Sighting{"old tractor", work,               {0, 0, 0, 1, 5, 0, 0, 0, 0}},
    Sighting{"combine harvester", work,         {0, 0, 0, 1, 3, 0, 0, 0, 0}},
    Sighting{"combine harvester at work", work, {0, 0, 0, 0, 3, 0, 0, 0, 0}},

    Sighting{"donkey cart", work,               {0, 0, 0, 0, 8, 0, 0, 5, 0}},
    Sighting{"wagon", work,                     {0, 0, 0, 0, 0, 0, 0, 2, 0}},
    Sighting{"rider", always,                   {0, 0, 0, 0, 8, 0, 0, 5, 0}},

    Sighting{"sailing boat", leisure,           {0, 0, 0, 0, 0, 0, 0, 0, 6}},
    Sighting{"fishing boat", early,             {0, 0, 0, 0, 0, 0, 0, 0, 5}},
    Sighting{"freighter", always,               {0, 0, 0, 0, 0, 0, 0, 0, 1}},
    Sighting{"motor yacht", leisure,            {0, 0, 0, 0, 0, 0, 0, 0, 3}},
    Sighting{"speedboat", leisure,              {0, 0, 0, 0, 0, 0, 0, 0, 4}},
    Sighting{"rowing boat", leisure,            {0, 0, 0, 0, 0, 0, 0, 0, 2}},
    Sighting{"tug", work,                       {0, 0, 0, 0, 0, 0, 0, 0, 1.5}},
    Sighting{"patrol boat", always,             {0, 0, 0, 0, 0, 0, 0, 0, 1}},
    Sighting{"sightseeing boat", leisure,       {0, 0, 0, 0, 0, 0, 0, 0, 1.5}},
    Sighting{"barge", work,                     {0, 0, 0, 0, 0, 0, 0, 0, 1}},
    Sighting{"tank ship", always,               {0, 0, 0, 0, 0, 0, 0, 0, 0.7}},
};

// By three hours, from midnight on.
constexpr std::array<double, 8> through_the_day(Hours hours) {
    switch (hours) {
        case Hours::always: return {0.8, 0.8, 1, 1, 1, 1, 1, 0.9};
        case Hours::commuters: return {0.3, 0.3, 1.5, 1, 1, 1.5, 1, 0.5};
        case Hours::work: return {0, 0.1, 1, 1.3, 1.2, 0.9, 0.1, 0};
        case Hours::early: return {0.4, 1.5, 1.8, 1.4, 0.9, 0.6, 0.3, 0.3};
        case Hours::school: return {0, 0, 2, 0.5, 1.5, 0.8, 0.2, 0};
        case Hours::leisure: return {0.1, 0.05, 0.3, 1, 1.4, 1.5, 1, 0.3};
        case Hours::night: return {1.6, 0.8, 0.8, 0.8, 0.8, 1, 1.5, 2};
    }
    return {};
}

const Sighting* row(std::string_view kind) {
    const auto found = std::ranges::find(kTable, kind, &Sighting::kind);
    return found == kTable.end() ? nullptr : &*found;
}

}  // namespace

Area area_of(Way way, double from_centre) {
    constexpr double kCentreReach = 130;
    switch (way) {
        case Way::freeway: return Area::freeway;
        case Way::paved: return Area::country;
        case Way::dirt: return Area::farm;
        case Way::street:
        case Way::boulevard: return from_centre < kCentreReach ? Area::centre : Area::suburb;
        case Way::old_town: return Area::old_town;
        case Way::sea: return Area::water;
    }
    return Area::country;
}

double share(std::string_view kind, Area area, double hour) {
    const Sighting* s = row(kind);
    if (s == nullptr) {
        return 0;
    }
    const auto part = static_cast<std::size_t>(std::clamp(hour, 0.0, 23.99) / 3);
    return s->in[static_cast<std::size_t>(area)] * through_the_day(s->hours)[part];
}

double usual_share(std::string_view kind) {
    const Sighting* s = row(kind);
    if (s == nullptr) {
        return 0;
    }
    double total = 0;
    int areas = 0;
    for (const double there : s->in) {
        total += there;
        areas += there > 0 ? 1 : 0;
    }
    return areas == 0 ? 0 : total / areas;
}

std::vector<std::string_view> kinds_in_the_table() {
    std::vector<std::string_view> names;
    std::ranges::transform(kTable, std::back_inserter(names), &Sighting::kind);
    return names;
}

std::vector<int> parked_kinds(const Fleet& fleet) {
    std::vector<int> out;
    for (std::size_t i = 0; i < fleet.kinds.size(); ++i) {
        const Sighting* s = row(fleet.kinds[i].name);
        const int times = s == nullptr ? 0 : static_cast<int>(s->parks * 2.5 + 0.5);
        out.insert(out.end(), static_cast<std::size_t>(times), static_cast<int>(i));
    }
    return out;
}
