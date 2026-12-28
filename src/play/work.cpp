#include "play/work.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "play/guide.hpp"

namespace play {

namespace {

constexpr int kLitter = 8, kEars = 12;
constexpr Coins kPerLitter = 2, kHarvestPay = 10;
constexpr double kReached = 3.2, kPullUp = 9;
constexpr double kSayEvery = 1;
constexpr double kGrowsBack = 600;  // seconds until the same ear counts again

double away_from(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

bool is_ripe(std::string_view state) {
    return ((state.starts_with("wheat[") || state.starts_with("carrots[") || state.starts_with("potatoes[")) && state.contains("age=7")) || (state.starts_with("beetroots[") && state.contains("age=3")) ||
           (state.starts_with("sweet_berry_bush[") && state.contains("age=3")) || (state.starts_with("cocoa[") && state.contains("age=2"));
}

}  // namespace

void Work::show(const std::string& player, PlayOrders& orders) {
    Menu menu{player, next_menu(), "Work for today", {}};
    if (tasks_.contains(player)) {
        menu.choices.push_back({"barrier", "Give up what you are doing", "No pay, and nobody is angry"});
    } else {
        menu.choices.push_back({"chest", "Deliver a parcel", "On foot or by car. Further away pays better"});
        menu.choices.push_back({"yellow_concrete", "Drive a passenger", "You need a car: click a parked one and drive"});
        menu.choices.push_back({"brush", "Pick up litter", std::format("{} pieces, {} coins each", kLitter, kPerLitter)});
        menu.choices.push_back({"wheat", "Help with the harvest", std::format("Click {} ripe plants in the fields: {} coins", kEars, kHarvestPay)});
        menu.choices.push_back({"fishing_rod", "Go fishing", "No need to sign up: the market pays for every fish"});
    }
    menus_[player] = menu.number;
    orders.menus.push_back(std::move(menu));
}

// A place where people walk, so it can be reached on foot.
std::optional<Spot> Work::somewhere(const PlayScene& scene, const Spot& from, double least, double most) {
    std::vector<const Stretch*> choices;
    const RegionKey low = region_of(from.x - most, from.z - most), high = region_of(from.x + most, from.z + most);
    for (int rx = low.first; rx <= high.first; ++rx) {
        for (int rz = low.second; rz <= high.second; ++rz) {
            if (!scene.network.has({rx, rz}) || !scene.is_built(rx * 512 + 256, rz * 512 + 256)) {
                continue;
            }
            for (const Stretch& s : scene.walkways.stretches({rx, rz})) {
                const double away = away_from(s.middle, from);
                if (away >= least && away <= most && scene.walkways.all()[static_cast<std::size_t>(s.lane)].junction < 0) {
                    choices.push_back(&s);
                }
            }
        }
    }
    if (choices.empty()) {
        return std::nullopt;
    }
    const Stretch& s = *choices[static_cast<std::size_t>(rng_.pick(0, static_cast<int>(choices.size()) - 1))];
    return scene.walkways.all()[static_cast<std::size_t>(s.lane)].path.at(rng_.range(s.from, s.to)).at;
}

bool Work::picked(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    const auto menu = menus_.find(e.player);
    if (menu == menus_.end() || menu->second != e.thing) {
        return false;
    }
    menus_.erase(menu);
    const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
    if (e.what != Happening::picked || viewer == scene.viewers.end()) {
        return true;
    }
    if (const auto task = tasks_.find(e.player); task != tasks_.end()) {
        clear_away(task->second, orders);
        tasks_.erase(task);
        orders.words.push_back({e.player, Where::chat, "You have put it aside."});
        return true;
    }
    const auto say = [&](std::string text) { orders.words.push_back({e.player, Where::chat, std::move(text)}); };
    Task task{};
    task.since = scene.now;
    task.from = viewer->at;
    switch (e.x) {
        case 0: {
            const auto to = somewhere(scene, viewer->at, 70, 240);
            if (!to) {
                say("Nothing to deliver around here. Try in a town.");
                return true;
            }
            task.kind = Kind::parcel;
            task.to = *to;
            task.pay = 6 + static_cast<Coins>(away_from(*to, viewer->at) / 10);
            task.label = std::format("Parcel no. {}", rng_.pick(1000, 9999));
            tasks_[e.player] = task;
            exchange({e.player, true, "bundle", 1, task.label, {}},
                     [this, player = e.player, label = task.label, pay = task.pay, from = viewer->at, to = *to](bool done, PlayOrders& out) {
                         const auto mine = tasks_.find(player);
                         if (mine == tasks_.end() || mine->second.label != label) {
                             return;
                         }
                         mine->second.has_parcel = done;
                         out.words.push_back({player, Where::chat, done ? std::format("{}: take it {}. {} coins on delivery.", label, way_to(from, to), pay) : "Your pockets are full. Make some room first."});
                         if (!done) {
                             tasks_.erase(mine);
                         }
                     },
                     orders);
            return true;
        }
        case 1: {
            task.kind = Kind::fare;
            tasks_[e.player] = task;
            say("Get into a car. Somebody will ask for a ride.");
            return true;
        }
        case 2: {
            task.kind = Kind::litter;
            for (int i = 0; i < 60 && static_cast<int>(task.pieces.size()) < kLitter; ++i) {
                const auto at = somewhere(scene, viewer->at, 4, 40);
                if (at && std::ranges::none_of(task.pieces, [&](const Piece& p) { return away_from(p.at, *at) < 2; }) && !scene.on_roadway(at->x, at->z)) {
                    task.pieces.push_back({scene.take_ids(2), *at});
                }
            }
            if (static_cast<int>(task.pieces.size()) < kLitter) {
                say("It is spotless here. Try a busier street.");
                return true;
            }
            for (const Piece& p : task.pieces) {
                orders.models.push_back({p.id, models_.litter, p.at, static_cast<float>(rng_.range(-180, 180)), 0});
                orders.handles.push_back({p.id + 1, p.at, 0.9F, 0.7F});
            }
            say(std::format("There are {} pieces of litter on the pavements around you. Click each of them.", kLitter));
            tasks_[e.player] = std::move(task);
            return true;
        }
        case 3:
            task.kind = Kind::harvest;
            tasks_[e.player] = task;
            say(std::format("Click {} ripe plants in the fields. The plants stay for the next helper.", kEars));
            return true;
        default: say("Any water will do. Cod 2 coins, salmon 3, rarer fish more."); return true;
    }
}

void Work::finish(const std::string& player, Coins pay, std::string_view words, PlayOrders& orders) {
    const Coins paid = ledger_.earn(player, pay);
    orders.words.push_back({player, Where::chat, std::format("{} +{} coins. You have {}.", words, paid, ledger_.account(player).balance)});
    orders.words.push_back({player, Where::sound, "minecraft:entity.experience_orb.pickup"});
}

void Work::clear_away(Task& task, PlayOrders& orders) {
    for (const Piece& p : task.pieces) {
        orders.remove.push_back(p.id);
        orders.remove.push_back(p.id + 1);
    }
    task.pieces.clear();
    if (task.passenger != 0) {
        orders.remove.push_back(task.passenger + 1);  // the rider before the seat
        orders.remove.push_back(task.passenger);
        task.passenger = 0;
    }
}

bool Work::clicked_thing(const PlayerEvent& e, PlayOrders& orders) {
    for (auto& [owner, task] : tasks_) {
        const auto piece = std::ranges::find_if(task.pieces, [&](const Piece& p) { return p.id + 1 == e.thing; });
        if (task.kind != Kind::litter || piece == task.pieces.end()) {
            continue;
        }
        if (owner != e.player) {
            orders.words.push_back({e.player, Where::action_bar, "Somebody is looking after this one."});
            return true;
        }
        orders.remove.push_back(piece->id);
        orders.remove.push_back(piece->id + 1);
        task.pieces.erase(piece);
        ledger_.earn(e.player, kPerLitter);
        if (task.pieces.empty()) {
            orders.words.push_back({e.player, Where::chat, std::format("Spotless! That made {} coins. You have {}.", kPerLitter * kLitter, ledger_.account(e.player).balance)});
            orders.words.push_back({e.player, Where::sound, "minecraft:entity.experience_orb.pickup"});
            tasks_.erase(owner);
        } else {
            orders.words.push_back({e.player, Where::action_bar, std::format("+{} coins, {} to go", kPerLitter, task.pieces.size())});
            orders.words.push_back({e.player, Where::sound, "minecraft:item.brush.brushing.generic"});
        }
        return true;
    }
    return false;
}

void Work::clicked_block(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    const auto found = tasks_.find(e.player);
    if (found == tasks_.end() || found->second.kind != Kind::harvest || !is_ripe(e.text)) {
        return;
    }
    std::erase_if(cut_, [&](const auto& entry) { return entry.second < scene.now; });
    if (!cut_.emplace(std::tuple{e.x, e.y, e.z}, scene.now + kGrowsBack).second) {
        orders.words.push_back({e.player, Where::action_bar, "That one is done."});
        return;
    }
    Task& task = found->second;
    if (++task.done < kEars) {
        orders.words.push_back({e.player, Where::action_bar, std::format("{} of {}", task.done, kEars)});
        orders.words.push_back({e.player, Where::sound, "minecraft:block.crop.break"});
        return;
    }
    tasks_.erase(found);
    finish(e.player, kHarvestPay, "A good day's work.", orders);
}

void Work::caught(const PlayerEvent& e, PlayOrders& orders) {
    static const std::map<std::string, Coins> kPrices{{"cod", 2}, {"salmon", 3}, {"pufferfish", 5}, {"tropical_fish", 6}};
    if (const auto price = kPrices.find(e.text); price != kPrices.end()) {
        finish(e.player, price->second, "A fine catch, and you may keep it.", orders);
    }
}

void Work::step(const PlayScene& scene, const std::function<std::optional<Driving>(const std::string&)>& driving, PlayOrders& orders) {
    now_ = scene.now;
    std::vector<std::string> over;
    for (auto& [player, task] : tasks_) {
        const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
        if (viewer == scene.viewers.end()) {
            continue;
        }
        const Spot& at = viewer->at;
        const bool speak = scene.now - task.said > kSayEvery;
        const auto show_way = [&](const Spot& to, std::string_view what) {
            if (speak) {
                task.said = scene.now;
                orders.words.push_back({player, Where::action_bar, std::format("{} {} - {} blocks", arrow(at, viewer->yaw, to), what, static_cast<int>(away_from(at, to)))});
            }
        };
        if (task.kind == Kind::parcel && task.has_parcel && !task.handing_over) {
            show_way(task.to, task.label);
            if (away_from(at, task.to) < kReached && std::abs(at.y - task.to.y) < 4 && seats_.find(player) == nullptr) {
                task.handing_over = true;
                // Only for the parcel itself: whoever lost it gets nothing.
                exchange({player, false, "bundle", 1, task.label, {}},
                         [this, who = player, label = task.label](bool done, PlayOrders& out) {
                             const auto mine = tasks_.find(who);
                             if (mine == tasks_.end() || mine->second.label != label) {
                                 return;
                             }
                             const Coins pay = mine->second.pay;
                             tasks_.erase(mine);
                             if (done) {
                                 finish(who, pay, "Delivered, thank you!", out);
                             } else {
                                 out.words.push_back({who, Where::chat, "And where is the parcel? No parcel, no pay."});
                             }
                         },
                         orders);
            }
        } else if (task.kind == Kind::fare) {
            const auto car = driving(player);
            if (task.passenger != 0 && !car) {
                orders.words.push_back({player, Where::chat, "Your passenger has gone on by foot."});
                over.push_back(player);
                continue;
            }
            if (!car || car->seats < 2) {
                continue;
            }
            const Spot& here = car->body.middle;
            if (task.pay == 0) {
                const auto from = somewhere(scene, here, 30, 130);
                const auto to = from ? somewhere(scene, *from, 90, 300) : std::nullopt;
                if (to) {
                    task.from = *from;
                    task.to = *to;
                    task.pay = 5 + static_cast<Coins>(away_from(*from, *to) / 9);
                    orders.words.push_back({player, Where::chat, std::format("Somebody needs a ride. Pick them up {}.", way_to(here, *from))});
                }
                continue;
            }
            const Spot& goal = task.has_passenger ? task.to : task.from;
            show_way(goal, task.has_passenger ? "Drive your passenger there" : "Your passenger waits there");
            if (away_from(here, goal) > kPullUp || std::abs(car->speed) > 0.6) {
                continue;
            }
            if (!task.has_passenger) {
                static constexpr std::array<std::string_view, 6> kPeople{"wide/kai", "slim/zuri", "wide/efe", "slim/noor", "slim/makena", "wide/ari"};
                task.has_passenger = true;
                task.passenger = scene.take_ids(2);
                boarding.push_back({player, car->machine, task.passenger, std::string(kPeople[static_cast<std::size_t>(rng_.pick(0, 5))])});
                orders.words.push_back({player, Where::chat, std::format("\"Thanks! I need to go {}, please.\"", way_to(here, task.to))});
            } else {
                finish(player, task.pay, "\"Perfect, keep the change.\"", orders);
                over.push_back(player);
            }
        }
    }
    for (const std::string& player : over) {
        clear_away(tasks_.at(player), orders);
        tasks_.erase(player);
    }
}

void Work::forget(const std::string& player, PlayOrders& orders) {
    menus_.erase(player);
    if (const auto task = tasks_.find(player); task != tasks_.end()) {
        clear_away(task->second, orders);
        tasks_.erase(task);
    }
}

}  // namespace play
