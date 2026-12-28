// Pets that belong to players. Somebody picks an animal at the pet shop or the shelter, gives it a name, and from then
// on it follows them, or sits and waits where it was told to. They are kept as text, so that they are there again
// after a restart. Animals that a player tamed in the ordinary way are not known here and never touched.
//
// What players do arrives as plain data, whatever the way it takes: see Deed.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "life/part.hpp"
#include "life/puppet.hpp"
#include "life/yards.hpp"

namespace pets {

struct Deed {
    enum class What : std::uint8_t {
        clicks,  // `thing`
        picks,   // line `choice` of the menu `thing`
        types    // `text` is what follows the command "pet"
    } what;
    std::string player;
    ThingId thing = 0;
    int choice = 0;
    bool sneaking = false;
    std::string text = {};
};

struct Reply {
    std::string player, text;
};
struct Offer {
    struct Line {
        std::string item, name, note;
    };
    std::string player;
    std::uint32_t number;
    std::string title;
    std::vector<Line> lines;
};

struct OwnPet {
    std::string owner, type, options, name;
    bool stays = false;
    Spot at;
    // From here on nothing is kept.
    Puppet self;            // id 0 while it is not in the world
    bool wants_place = false;
    double again = 0;       // when to try next
    int refused = 0;        // ways to its owner that were not found, one after the other
};

constexpr std::uint32_t kFirstMenu = 0x50000000;  // numbers of menus from here on are for pets
constexpr int kMostPets = 3;                      // for each player

// Letters, digits and simple signs, at most 16; empty if nothing is left.
std::string clean_name(std::string_view wanted);

class Adoption {
public:
    void hear(Deed deed) { deeds_.push_back(std::move(deed)); }
    void step(Scene& scene, Yards& yards);
    void heard(int tag, const GroundQuestion& question, const Ground& ground, Scene& scene);
    void found(ThingId id, const Whereabouts& where);
    void no_way(ThingId id);

    std::vector<Reply> take_replies() { return std::exchange(replies_, {}); }
    std::vector<Offer> take_offers() { return std::exchange(offers_, {}); }

    int count() const;  // in the world now
    const std::vector<OwnPet>& all() const { return pets_; }

    std::string to_text() const;
    // All or nothing: false, and nothing changes, if any line makes no sense.
    bool read(std::string_view text);
    // Goes up when there is something new to keep.
    std::uint64_t changes() const { return changes_; }

private:
    void carry_out(const Deed& deed, Scene& scene, Yards& yards);
    void clicked(const Deed& deed, Yards& yards);
    void picked(const Deed& deed, Scene& scene, Yards& yards);
    void typed(const Deed& deed, Scene& scene);
    void tell(OwnPet& pet, bool stays);
    void look_after(Scene& scene, OwnPet& pet, int index);
    void vanish(Scene& scene, OwnPet& pet);
    void appear(Scene& scene, OwnPet& pet);
    void say(const std::string& player, std::string text) { replies_.push_back({player, std::move(text)}); }
    std::vector<OwnPet*> of(const std::string& player);
    OwnPet* chosen(const std::string& player);  // the one they last had to do with

    std::vector<OwnPet> pets_;
    std::vector<Deed> deeds_;
    std::vector<Reply> replies_;
    std::vector<Offer> offers_;
    std::map<std::string, ThingId> asked_;       // the animal that a player's menu is about
    std::map<std::string, std::string> chosen_;  // by player, a pet's name
    std::uint64_t changes_ = 0;
};

}  // namespace pets
