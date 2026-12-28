#include "life/adoption.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <numbers>
#include <ranges>

namespace pets {

namespace {

constexpr int kFirstTag = 1 << 24;                  // of questions; see pets.cpp
constexpr double kStaysClose = 3.2, kComesAtOnce = 22;
constexpr double kShown = 60, kHidden = 90;         // a waiting pet, from the nearest player
constexpr double kEvery = 0.8, kTryAgain = 5;       // seconds
constexpr int kGivesUp = 3;
constexpr double kShoulder = 1.42;
constexpr std::size_t kLongestName = 16;
constexpr std::array<std::array<int, 2>, 4> kBeside{{{2, 0}, {-2, 0}, {0, 2}, {0, -2}}};
constexpr std::array<std::string_view, 12> kNames{"Biscuit", "Pepper", "Ziggy", "Milo", "Luna", "Banjo", "Poppy", "Archie", "Olive", "Mango", "Teddy", "Willow"};

const Viewer* find(const std::vector<Viewer>& viewers, const std::string& name) {
    const auto found = std::ranges::find(viewers, name, &Viewer::name);
    return found == viewers.end() ? nullptr : &*found;
}

std::string_view word_for(const std::string& type) { return type == "wolf" ? "dog" : type; }

bool same_word(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

bool is_kept_type(std::string_view type) { return type == "wolf" || type == "cat" || type == "parrot" || type == "rabbit"; }

Spot on_shoulder(const Viewer& owner) {
    const double yaw = owner.yaw * std::numbers::pi / 180;
    // A little back, so that it is not in the way of its owner's eyes.
    return {owner.at.x - std::cos(yaw) * 0.38 + std::sin(yaw) * 0.12, owner.at.y + kShoulder, owner.at.z - std::sin(yaw) * 0.38 - std::cos(yaw) * 0.12};
}

}  // namespace

std::string clean_name(std::string_view wanted) {
    std::string name;
    for (const char c : wanted) {
        const bool fits = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '\'' || (c == ' ' && !name.empty() && name.back() != ' ');
        if (fits && name.size() < kLongestName) {
            name += c;
        }
    }
    if (name.ends_with(' ')) {
        name.pop_back();
    }
    return name;
}

int Adoption::count() const {
    return static_cast<int>(std::ranges::count_if(pets_, [](const OwnPet& pet) { return pet.self.id != 0; }));
}

std::vector<OwnPet*> Adoption::of(const std::string& player) {
    std::vector<OwnPet*> theirs;
    for (OwnPet& pet : pets_) {
        if (pet.owner == player) {
            theirs.push_back(&pet);
        }
    }
    return theirs;
}

OwnPet* Adoption::chosen(const std::string& player) {
    const auto theirs = of(player);
    const auto found = std::ranges::find_if(theirs, [&](const OwnPet* pet) { return pet->name == chosen_[player]; });
    return found != theirs.end() ? *found : theirs.empty() ? nullptr : theirs.back();
}

void Adoption::step(Scene& scene, Yards& yards) {
    for (const Deed& deed : std::exchange(deeds_, {})) {
        carry_out(deed, scene, yards);
    }
    for (std::size_t i = 0; i < pets_.size(); ++i) {
        look_after(scene, pets_[i], static_cast<int>(i));
    }
}

void Adoption::carry_out(const Deed& deed, Scene& scene, Yards& yards) {
    switch (deed.what) {
        case Deed::What::clicks: clicked(deed, yards); break;
        case Deed::What::picks: picked(deed, scene, yards); break;
        case Deed::What::types: typed(deed, scene); break;
    }
}

void Adoption::tell(OwnPet& pet, bool stays) {
    if (pet.stays == stays) {
        return;
    }
    pet.stays = stays;
    pet.again = 0;
    pet.refused = 0;
    pet.wants_place = false;
    if (pet.self.id != 0) {
        pet.at = pet.self.at;
        if (stays && pet.type == "parrot") {
            pet.at.y -= kShoulder;  // from the shoulder to the ground beside its owner
        }
    }
    ++changes_;
}

void Adoption::clicked(const Deed& deed, Yards& yards) {
    const auto own = std::ranges::find_if(pets_, [&](const OwnPet& pet) { return pet.self.id != 0 && pet.self.id == deed.thing; });
    if (own != pets_.end()) {
        if (own->owner != deed.player) {
            say(deed.player, std::format("This is {}. They belong to {}.", own->name, own->owner));
            return;
        }
        chosen_[deed.player] = own->name;
        if (deed.sneaking) {
            say(deed.player, std::format("This is {}. Type /pet name NEW NAME to call them something else.", own->name));
            return;
        }
        tell(*own, !own->stays);
        say(deed.player, own->stays ? std::format("{} stays here.", own->name) : std::format("{} comes with you.", own->name));
        return;
    }
    const Resident* animal = yards.for_adoption(deed.thing);
    if (animal == nullptr) {
        return;
    }
    if (of(deed.player).size() >= static_cast<std::size_t>(kMostPets)) {
        say(deed.player, std::format("You have {} pets already, and nobody can look after more.", kMostPets));
        return;
    }
    asked_[deed.player] = deed.thing;
    const std::string_view word = word_for(animal->type);
    offers_.push_back({deed.player, kFirstMenu, std::format("Adopt this {}?", word), {{"lead", "Yes, come home with me", "It follows you. Click it to make it stay."}, {"barrier", "Not today", ""}}});
}

void Adoption::picked(const Deed& deed, Scene& scene, Yards& yards) {
    const auto asked = asked_.find(deed.player);
    if (deed.thing != kFirstMenu || asked == asked_.end()) {
        return;
    }
    const ThingId id = asked->second;
    asked_.erase(asked);
    if (deed.choice != 0) {
        return;
    }
    const auto theirs = of(deed.player);
    if (theirs.size() >= static_cast<std::size_t>(kMostPets)) {
        return;
    }
    const Resident* animal = yards.for_adoption(id);
    if (animal == nullptr) {
        say(deed.player, "Somebody else has just taken this one home.");
        return;
    }
    OwnPet pet;
    pet.owner = deed.player;
    pet.type = animal->type;
    pet.options = animal->options;
    pet.at = animal->self.at;
    for (std::size_t n = 0; n < kNames.size(); ++n) {
        pet.name = kNames[(id + n) % kNames.size()];
        if (std::ranges::none_of(theirs, [&](const OwnPet* other) { return other->name == pet.name; })) {
            break;
        }
    }
    yards.give_away(scene, id);
    chosen_[deed.player] = pet.name;
    say(deed.player, std::format("This is {}, and they are yours now. Type /pet name NEW NAME to call them something else; click them to make them stay or come.", pet.name));
    pets_.push_back(std::move(pet));
    appear(scene, pets_.back());
    ++changes_;
}

void Adoption::typed(const Deed& deed, Scene& scene) {
    const auto space = deed.text.find(' ');
    const std::string verb = deed.text.substr(0, space);
    const std::string_view rest = space == std::string::npos ? std::string_view{} : std::string_view(deed.text).substr(space + 1);
    const auto theirs = of(deed.player);
    if (theirs.empty()) {
        say(deed.player, "You have no pet yet. Click one at a pet shop or an animal shelter to take it home.");
        return;
    }
    if (verb == "name") {
        OwnPet* pet = chosen(deed.player);
        const std::string name = clean_name(rest);
        if (name.empty()) {
            say(deed.player, "A name has letters, digits or spaces, and at most 16 of them.");
        } else if (std::ranges::any_of(theirs, [&](const OwnPet* other) { return other != pet && same_word(other->name, name); })) {
            say(deed.player, std::format("Another of your pets is called {}.", name));
        } else {
            say(deed.player, std::format("{} is called {} now.", pet->name, name));
            pet->name = name;
            chosen_[deed.player] = name;
            // The name hangs over its head, and is only given when it is made.
            vanish(scene, *pet);
            appear(scene, *pet);
            ++changes_;
        }
    } else if (verb == "call" || verb == "stay") {
        for (OwnPet* pet : theirs) {
            tell(*pet, verb == "stay");
        }
        say(deed.player, verb == "stay" ? "They stay where they are." : "They are on their way to you.");
    } else if (verb == "rehome") {
        const auto found = std::ranges::find_if(pets_, [&](const OwnPet& pet) { return pet.owner == deed.player && same_word(pet.name, rest); });
        if (found == pets_.end()) {
            say(deed.player, "Type /pet rehome and the name of the pet that is to live with somebody else.");
        } else {
            say(deed.player, std::format("{} has found a new home. They will miss you.", found->name));
            vanish(scene, *found);
            pets_.erase(found);
            ++changes_;
        }
    } else {
        std::string text = "Your pets:";
        for (const OwnPet* pet : theirs) {
            text += std::format("\n {} the {}, {}", pet->name, word_for(pet->type), pet->stays ? std::format("waiting at {:.0f} {:.0f} {:.0f}", pet->at.x, pet->at.y, pet->at.z) : "coming with you");
        }
        say(deed.player, text + "\nType /pet name, /pet call, /pet stay or /pet rehome.");
    }
}

void Adoption::vanish(Scene& scene, OwnPet& pet) {
    if (pet.self.id != 0) {
        pet.at = pet.self.at;
        scene.orders.remove.push_back(pet.self.id);
        pet.self = {};
    }
}

void Adoption::appear(Scene& scene, OwnPet& pet) {
    pet.self = {};
    pet.self.id = scene.take_ids(1);
    pet.self.at = pet.at;
    pet.wants_place = false;
    pet.refused = 0;
    // A parrot rides on its owner, which only a puppet can.
    scene.orders.mobs.push_back({pet.self.id, pet.type, pet.type == "parrot" ? Mind::none : Mind::limited, pet.options + ";name=" + pet.name, pet.at, 0});
}

void Adoption::look_after(Scene& scene, OwnPet& pet, int index) {
    if (pet.self.id != 0 && scene.lost(pet.self.id)) {
        vanish(scene, pet);
        pet.again = scene.time + kTryAgain;
    }
    const Viewer* owner = find(scene.viewers, pet.owner);
    const bool here = pet.self.id != 0;
    if (pet.stays || owner == nullptr) {
        const double away = scene.nearest_viewer(pet.at.x, pet.at.z);
        if (here && (!pet.stays || away > kHidden)) {
            vanish(scene, pet);
        } else if (!here && pet.stays && away < kShown && scene.time >= pet.again) {
            appear(scene, pet);
        } else if (here) {
            if (pet.type == "parrot") {
                pet.self.go(pet.at, 1, pet.self.yaw, 0, scene.orders);
            }
            pet.self.hold(Posture::sit, 0, scene.orders);
            if (scene.time >= pet.again) {
                pet.again = scene.time + kEvery;
                scene.orders.where.push_back(pet.self.id);
            }
        }
        return;
    }
    if (pet.type == "parrot") {
        pet.at = on_shoulder(*owner);
        if (!here) {
            if (scene.time >= pet.again) {
                appear(scene, pet);
            }
            return;
        }
        pet.self.at = pet.at;
        pet.self.yaw = owner->yaw;
        scene.orders.steps.push_back({pet.self.id, pet.at, owner->yaw, 0});
        pet.self.hold(Posture::sit, 0, scene.orders);
        return;
    }
    if (scene.time < pet.again) {
        return;
    }
    pet.again = scene.time + kEvery;
    const double away = here ? std::hypot(distance(pet.self.at, owner->at), pet.self.at.y - owner->at.y) : kComesAtOnce;
    if (away >= kComesAtOnce || pet.refused >= kGivesUp) {
        // It turns up beside its owner, wherever there is ground to stand on.
        pet.wants_place = true;
        for (std::size_t n = 0; n < kBeside.size(); ++n) {
            scene.ask({static_cast<int>(std::floor(owner->at.x)) + kBeside[n][0], static_cast<int>(std::floor(owner->at.y)), static_cast<int>(std::floor(owner->at.z)) + kBeside[n][1], 2}, kFirstTag + index * 8 + static_cast<int>(n));
        }
        return;
    }
    scene.orders.where.push_back(pet.self.id);
    if (away > kStaysClose) {
        pet.self.hold(Posture::stand, 0, scene.orders);
        scene.orders.walks.push_back({pet.self.id, owner->at, away > 9 ? 1.7F : 1.2F});
    }
}

void Adoption::heard(int tag, const GroundQuestion& question, const Ground& ground, Scene& scene) {
    const auto index = static_cast<std::size_t>((tag - kFirstTag) / 8);
    if (index >= pets_.size() || !pets_[index].wants_place || ground.kind != GroundKind::ground) {
        return;
    }
    OwnPet& pet = pets_[index];
    const Viewer* owner = find(scene.viewers, pet.owner);
    // The list may have changed since the question: only ground beside its own owner will do.
    if (owner == nullptr || std::abs(ground.height - owner->at.y) > 1.6 || std::abs(question.x - owner->at.x) > 6 || std::abs(question.z - owner->at.z) > 6) {
        return;
    }
    vanish(scene, pet);
    pet.at = {question.x + 0.5, ground.height, question.z + 0.5};
    appear(scene, pet);
}

void Adoption::found(ThingId id, const Whereabouts& where) {
    const auto pet = std::ranges::find_if(pets_, [&](const OwnPet& p) { return p.self.id != 0 && p.self.id == id; });
    if (pet == pets_.end() || where.presence == Presence::gone) {
        return;
    }
    pet->self.at = where.at;
    if (pet->stays && distance(pet->at, where.at) > 0.5) {
        ++changes_;
    }
    pet->at = where.at;
}

void Adoption::no_way(ThingId id) {
    const auto pet = std::ranges::find_if(pets_, [&](const OwnPet& p) { return p.self.id != 0 && p.self.id == id; });
    if (pet != pets_.end()) {
        ++pet->refused;
    }
}

std::string Adoption::to_text() const {
    std::string text;
    for (const OwnPet& pet : pets_) {
        text += std::format("{}|{}|{}|{}|{}|{:.2f}|{:.2f}|{:.2f}\n", pet.owner, pet.type, pet.options, pet.name, pet.stays ? "stays" : "comes", pet.at.x, pet.at.y, pet.at.z);
    }
    return text;
}

bool Adoption::read(std::string_view text) {
    std::vector<OwnPet> all;
    for (const auto line : text | std::views::split('\n')) {
        if (line.empty()) {
            continue;
        }
        std::vector<std::string> fields;
        for (const auto field : line | std::views::split('|')) {
            fields.emplace_back(field.begin(), field.end());
        }
        if (fields.size() != 8 || fields[0].empty() || !is_kept_type(fields[1]) || clean_name(fields[3]) != fields[3] || fields[3].empty() || (fields[4] != "stays" && fields[4] != "comes")) {
            return false;
        }
        OwnPet pet;
        pet.owner = fields[0];
        pet.type = fields[1];
        pet.options = fields[2];
        pet.name = fields[3];
        pet.stays = fields[4] == "stays";
        for (const auto& [value, field] : {std::pair{&pet.at.x, 5UZ}, std::pair{&pet.at.y, 6UZ}, std::pair{&pet.at.z, 7UZ}}) {
            const std::string& digits = fields[field];
            const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), *value);
            if (error != std::errc{} || end != digits.data() + digits.size() || !std::isfinite(*value)) {
                return false;
            }
        }
        all.push_back(std::move(pet));
    }
    pets_ = std::move(all);
    return true;
}

}  // namespace pets
