#include "play/play.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>
#include <set>
#include <utility>

#include "core/world.hpp"
#include "life/cast.hpp"
#include "play/talk.hpp"

namespace play {

namespace {

constexpr double kGripReach = 7.5;          // things nearer than this can be clicked
constexpr double kGripSpeed = 4;            // faster ones cannot
constexpr double kReach = 8;                // to get into something, or to buy
constexpr double kGone = 105;               // machines further than this from everybody are taken away
constexpr double kStaysAlone = 240;         // seconds, if someone has used it and nobody is near
constexpr int kOffersEach = 7, kOffersAll = 20;
constexpr double kOffersFrom = 14, kOffersTo = 60;
constexpr int kQuestions = 170;             // about the ground, in one step
constexpr double kAbsent = 1.5;             // seconds without a sign of a player who sits
constexpr double kDealLasts = 90;
constexpr double kPersonWidth = 0.55;

double away_from(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

ModelPart box(std::string block, float x0, float x1, float y0, float y1, float z0, float z1) { return {std::move(block), x0, y0, z0, x1 - x0, y1 - y0, z1 - z0}; }

std::uint16_t model_named(const Fleet& fleet, std::string_view name) {
    const auto found = std::ranges::find(fleet.models, name, &Model::name);
    return found == fleet.models.end() ? 0 : static_cast<std::uint16_t>(found - fleet.models.begin());
}

std::string article(std::string_view name) { return std::format("{} {}", std::string_view("aeiou").contains(name.front()) || name == "suv" ? "an" : "a", name == "suv" ? "SUV" : name); }

Setting setting_at(const Network& network, double x, double z) {
    const RegionKey region = region_of(x, z);
    return Network::is_old_town(region) ? Setting::old_town : network.atlas().city(region.first, region.second) ? Setting::city : Setting::country;
}

}  // namespace

Fleet with_play_models(Fleet fleet) {
    fleet.models.push_back({"play seat", {box("air", -0.01F, 0.01F, 0, 0.01F, -0.01F, 0.01F)}});
    fleet.models.push_back({"play lift", {box("smooth_stone", -0.98F, 0.98F, -0.12F, 0.02F, -0.98F, 0.98F), box("gray_concrete", -0.98F, 0.98F, 2.55F, 2.7F, -0.98F, 0.98F), box("sea_lantern", -0.4F, 0.4F, 2.52F, 2.56F, -0.4F, 0.4F),
                                           box("iron_block", -0.98F, 0.98F, 0.95F, 1.03F, -0.98F, -0.9F), box("iron_block", -0.98F, -0.9F, 0.95F, 1.03F, -0.98F, 0.98F), box("iron_block", 0.9F, 0.98F, 0.95F, 1.03F, -0.98F, 0.98F)}});
    fleet.models.push_back({"play parcel", {box("birch_planks", -0.35F, 0.35F, 0, 0.5F, -0.3F, 0.3F), box("red_wool", -0.36F, 0.36F, 0, 0.51F, -0.05F, 0.05F)}});
    fleet.models.push_back({"play litter", {box("white_wool", -0.22F, 0.02F, 0, 0.12F, -0.1F, 0.14F), box("red_concrete", 0.08F, 0.2F, 0, 0.26F, -0.2F, -0.08F), box("light_blue_wool", -0.1F, 0.24F, 0, 0.05F, 0.1F, 0.3F)}});
    fleet.models.push_back({"play ball", {box("white_concrete", -0.17F, 0.17F, 0, 0.34F, -0.17F, 0.17F), box("black_concrete", -0.18F, 0.18F, 0.1F, 0.24F, -0.08F, 0.08F), box("black_concrete", -0.08F, 0.08F, 0.1F, 0.24F, -0.18F, 0.18F)}});
    return fleet;
}

Play::Play(const Network& network, const Fleet& fleet, std::uint64_t seed)
    : network_(network), fleet_(fleet), rng_(stream_seed(seed, "play")), seats_(model_named(fleet, "play seat"), slow_steps_), lifts_(seats_, model_named(fleet, "play lift")), taxis_(seats_, ledger_, fleet),
      work_(seats_, ledger_, {model_named(fleet, "play parcel"), model_named(fleet, "play litter")}, seed), seat_model_(model_named(fleet, "play seat")), ball_model_(model_named(fleet, "play ball")) {
    const auto number = [this] { return ++menus_; };
    lifts_.next_menu = taxis_.next_menu = work_.next_menu = number;
    work_.exchange = [this](Exchange what, std::function<void(bool, PlayOrders&)> then, PlayOrders& orders) { exchange(std::move(what), std::move(then), orders); };
}

bool Play::is_quick() const {
    return lifts_.is_busy() || std::ranges::any_of(seats_.all(), [](const auto& entry) { return entry.second.carrier == Carrier::machine; });
}

std::vector<Obstacle> Play::obstacles() const {
    // The outline of each, closely enough that no lane passes between two points.
    std::vector<Obstacle> out;
    for (const Machine& m : machines_) {
        const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m.kind)];
        const Body b = body_of(m.ride, kind);
        const int along = std::max(1, static_cast<int>(std::ceil(b.length))), across = std::max(1, static_cast<int>(std::ceil(b.width)));
        for (int i = 0; i <= along; ++i) {
            for (int k = 0; k <= across; ++k) {
                const double ahead = b.length * (static_cast<double>(i) / along - 0.5), side = b.width * (static_cast<double>(k) / across - 0.5);
                out.push_back({{b.middle.x + b.along_x * ahead + b.along_z * side, b.middle.y, b.middle.z + b.along_z * ahead - b.along_x * side}});
            }
        }
    }
    return out;
}

std::vector<ThingId> Play::take_new_vehicles() { return std::exchange(taxis_.new_vehicles, {}); }
std::vector<Step> Play::take_slow_steps() {
    std::vector<Step> steps = std::move(slow_steps_);
    slow_steps_.clear();  // Seats keeps a reference to it
    return steps;
}
std::vector<Boarding> Play::take_boardings() { return std::exchange(boardings_, {}); }

Machine* Play::machine(ThingId id) {
    const auto m = std::ranges::find(machines_, id, &Machine::id);
    return m == machines_.end() ? nullptr : &*m;
}

void Play::add_machine(int kind, const Spot& at, double yaw, ThingId id) {
    const VehicleKind& k = fleet_.kinds[static_cast<std::size_t>(kind)];
    Machine m;
    m.id = id;
    m.kind = kind;
    m.look = k.looks.empty() ? 0 : rng_.of(k.looks);
    for (const Crew& member : k.crew) {
        m.crew_types.push_back(rng_.pick(0, static_cast<int>(member.types.size()) - 1));
    }
    m.ride.x = at.x;
    m.ride.z = at.z;
    m.ride.yaw = yaw;
    m.ride.front_y = m.ride.rear_y = at.y;
    machines_.push_back(std::move(m));
}

void Play::exchange(Exchange what, std::function<void(bool, PlayOrders&)> then, PlayOrders& orders) {
    orders.exchanges.push_back(std::move(what));
    after_exchange_.push_back(std::move(then));
}

void Play::settle_up() {
    PlayOrders nobody_hears;
    for (auto* waiting : {&after_exchange_sent_, &after_exchange_}) {
        for (const auto& then : *waiting) {
            then(false, nobody_hears);
        }
        waiting->clear();
    }
    taxis_.settle_up();
}

PlayOrders Play::step(const PlayNews& news, const PlayScene& scene) {
    PlayOrders orders;
    const double seconds = before_ < 0 ? 0 : std::clamp(scene.now - before_, 0.0, 0.25);
    before_ = scene.now;
    hear(news, scene, orders);
    lifts_.step(seconds, scene, orders);
    run_machines(seconds, scene, orders);
    if (scene.whole) {
        taxis_.way_out = [&](const Body& body, double side) { return play::way_out(body, side, terrain_, others_near(body.middle, 0, scene)); };
        for (const auto& [player, sitter] : seats_.all()) {
            if (sitter.carrier == Carrier::traffic) {
                terrain_.look_round(sitter.at.x, sitter.at.z, sitter.at.y - 0.5, 6, scene.now, 30);
            }
        }
        taxis_.step(scene, orders);
        work_.step(
            scene,
            [&](const std::string& player) -> std::optional<Work::Driving> {
                const Sitter* s = seats_.find(player);
                const Machine* m = s != nullptr && s->carrier == Carrier::machine && s->place == 0 ? machine(s->on) : nullptr;
                if (m == nullptr) {
                    return std::nullopt;
                }
                const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m->kind)];
                return Work::Driving{m->id, body_of(m->ride, kind), m->ride.speed, kind.looks.empty() || kind.ways == only(Way::sea) ? 1 : handling_of(kind).seats.size()};
            },
            orders);
        for (const Work::Boarding& b : std::exchange(work_.boarding, {})) {
            if (const Machine* m = machine(b.machine)) {
                const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m->kind)];
                const Body body = body_of(m->ride, kind);
                const Spot at = seat_place(handling_of(kind).seats[1], body);
                const float yaw = yaw_of(body.along_x, body.along_z);
                orders.models.push_back({b.id, seat_model_, at, yaw, 0});
                orders.mobs.push_back({b.id + 1, "mannequin", Mind::none, std::format("variant={};ride={}", b.skin, b.id), at, yaw});
                passengers_[b.id] = {b.machine, b.driver};
            }
        }
        std::erase_if(passengers_, [&](const auto& entry) { return work_.passenger_of(entry.second.second) != entry.first; });
        offer_machines(scene, orders);
        run_grips(scene, orders);
        look_about(scene, orders);
        terrain_.forget_old(scene.now);
    }
    run_ball(seconds, scene, orders);
    orders.questions = terrain_.take_questions();
    sent_ = orders;
    after_exchange_sent_ = std::move(after_exchange_);
    after_exchange_.clear();
    return orders;
}

// ---- What happened ----

void Play::hear(const PlayNews& news, const PlayScene& scene, PlayOrders& orders) {
    hour_ = news.hour;
    raining_ = news.raining;
    terrain_.hear(news.grounds, scene.now);
    // Answers to what was handed over. Without an answer nothing is known, so they wait.
    for (std::size_t i = 0; i < after_exchange_sent_.size(); ++i) {
        after_exchange_sent_[i](i < news.exchanges.size() && news.exchanges[i], orders);
    }
    after_exchange_sent_.clear();
    for (std::size_t i = 0; i < sent_.models.size() && i < news.models.size(); ++i) {
        if (!news.models[i]) {
            if (Machine* m = machine(sent_.models[i].id)) {
                m->abandoned = 1e9;  // its chunk is not there; away with it
            }
        }
    }
    for (std::size_t i = 0; i < sent_.steps.size() && i < news.steps.size(); ++i) {
        if (!news.steps[i]) {
            if (Machine* m = machine(sent_.steps[i].id)) {
                m->abandoned = 1e9;
            }
        }
    }
    for (std::size_t i = 0; i < sent_.seats.size() && i < news.seats.size(); ++i) {
        const Sitter* s = seats_.find(sent_.seats[i].player);
        if (!news.seats[i] && s != nullptr && s->seat == sent_.seats[i].on) {
            say(sent_.seats[i].player, Where::action_bar, "You cannot sit down just now.", orders);
            seats_.vacate(sent_.seats[i].player, orders);
        }
    }
    keys_.clear();
    for (const Keys& k : news.keys) {
        keys_[k.player] = k;
    }
    lifts_.hear(news, scene, orders);
    taxis_.hear(news, orders);
    for (const PlayerEvent& e : news.events) {
        hear(e, scene, orders);
    }
    // Someone may vanish without a word, when they change worlds for example.
    std::vector<std::string> gone;
    for (const auto& [player, sitter] : seats_.all()) {
        if (std::ranges::contains(scene.viewers, player, &Viewer::name)) {
            absent_.erase(player);
        } else if (absent_.try_emplace(player, scene.now).first->second < scene.now - kAbsent) {
            gone.push_back(player);
        }
    }
    for (const std::string& player : gone) {
        someone_left(player, scene, orders);
    }
}

void Play::hear(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    switch (e.what) {
        case Happening::joined: {
            const Account& account = ledger_.account(e.player);
            say(e.player, Where::chat, std::format("Welcome! You have {} coins. Click people, cars and lift buttons, or type /city to see what there is to do.", account.balance), orders);
            break;
        }
        case Happening::left: someone_left(e.player, scene, orders); break;
        case Happening::clicked_thing: clicked_thing(e, scene, orders); break;
        case Happening::clicked_block:
            if (is_lift_button(e.text)) {
                lifts_.clicked(e, orders);
            } else {
                work_.clicked_block(e, scene, orders);
                boardings_.push_back({e.player, 0, false});
            }
            break;
        case Happening::clicked_air: {
            const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
            if (viewer != scene.viewers.end() && !taxis_.wave(*viewer, scene, orders)) {
                boardings_.push_back({e.player, 0, false});
            }
            break;
        }
        case Happening::wants_out: {
            const Sitter* sitter = seats_.find(e.player);
            if (sitter == nullptr || sitter->seat != e.thing) {
                boardings_.push_back({e.player, e.thing, true});
            } else if (e.text == "gone") {
                const Carrier carrier = sitter->carrier;
                seats_.vacate(e.player, orders);
                if (carrier == Carrier::traffic) {
                    taxis_.forget(e.player, scene);
                }
            } else {
                get_out(e.player, scene, orders);
            }
            break;
        }
        case Happening::picked:
        case Happening::closed: {
            if (const auto deal = deals_.find(e.thing); deal != deals_.end()) {
                const Deal mine = std::move(deal->second);
                deals_.erase(deal);
                if (e.what == Happening::picked && mine.player == e.player) {
                    buy(e, mine, orders);
                }
            } else if (!work_.picked(e, scene, orders) && !taxis_.picked(e, scene, orders) && e.what == Happening::picked) {
                lifts_.picked(e, scene, orders);
            }
            break;
        }
        case Happening::command: command(e, scene, orders); break;
        case Happening::sent: taxis_.sent(e, orders); break;
        case Happening::caught: work_.caught(e, orders); break;
        case Happening::used:
            if (e.text == "guide") {
                guide(e.player, scene, orders);
            }
            break;
    }
}

void Play::clicked_thing(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
    if (viewer == scene.viewers.end()) {
        return;
    }
    for (auto& [owner, ball] : balls_) {
        if (ball.id + 1 == e.thing) {
            // Kicked the way one looks; higher when looking up, harder with the left button.
            const double yaw = viewer->yaw * std::numbers::pi / 180, force = e.left_button ? 15 : 8;
            ball.vx = -std::sin(yaw) * force;
            ball.vz = std::cos(yaw) * force;
            ball.vy = std::clamp(3.5 - viewer->pitch / 10.0, 2.0, 9.0);
            ball.idle = 0;
            say(e.player, Where::sound, "minecraft:entity.player.attack.weak", orders);
            return;
        }
    }
    if (work_.clicked_thing(e, orders)) {
        return;
    }
    const auto grip = std::ranges::find_if(grips_, [&](const auto& entry) { return e.thing >= entry.second.first && e.thing < entry.second.first + entry.second.at.size(); });
    if (grip != grips_.end()) {
        const ThingId of = grip->second.of;
        // Those who ride on a bus or a train have keys as well.
        if (seats_.find(e.player) != nullptr || keys_.contains(e.player)) {
            return;
        }
        if (Machine* m = machine(of)) {
            get_into(e.player, *m, scene, orders);
            return;
        }
        const auto parked = std::ranges::find(scene.parked, of, &ParkedCar::id);
        if (parked != scene.parked.end()) {
            Machine m;
            m.id = parked->id;
            m.kind = parked->kind;
            m.look = parked->look;
            m.crew_types.assign(fleet_.kinds[static_cast<std::size_t>(m.kind)].crew.size(), 0);
            m.ride.x = parked->body.middle.x;
            m.ride.z = parked->body.middle.z;
            m.ride.yaw = yaw_of(parked->body.along_x, parked->body.along_z) * std::numbers::pi / 180;
            m.ride.front_y = m.ride.rear_y = parked->body.middle.y;
            m.drawn = true;
            m.last = model_place_of(fleet_.kinds[static_cast<std::size_t>(m.kind)], parked->body);
            m.last_yaw = yaw_of(parked->body.along_x, parked->body.along_z);
            scene.give_up_parked(m.id);
            machines_.push_back(std::move(m));
            get_into(e.player, machines_.back(), scene, orders);
            return;
        }
        if (taxis_.clicked(e.player, of, scene, orders)) {
            return;
        }
        boardings_.push_back({e.player, of, false});
        return;
    }
    // Whoever sits at the wheel answers for the vehicle.
    constexpr ThingId kIdsOfAVehicle = 8;
    const auto driven = std::ranges::find_if(scene.traffic.vehicles(), [&](const Vehicle& v) { return e.thing >= v.id && e.thing < v.id + kIdsOfAVehicle; });
    if (driven != scene.traffic.vehicles().end()) {
        if (!keys_.contains(e.player) && !taxis_.clicked(e.player, driven->id, scene, orders)) {
            boardings_.push_back({e.player, driven->id, false});
        }
        return;
    }
    const auto person = std::ranges::find(scene.people, e.thing, &Somebody::id);
    if (person == scene.people.end()) {
        boardings_.push_back({e.player, e.thing, false});
        return;
    }
    if (away_from(person->at, viewer->at) > kReach || seats_.find(e.player) != nullptr) {
        return;
    }
    const auto shop = person->child ? std::nullopt : shop_of(person->role, person->id);
    if (!shop || e.sneaking || e.left_button) {
        speak(*person, e.player, scene, orders);
        return;
    }
    if (!person->open) {
        say(e.player, Where::chat, "\"We are closed. Come back tomorrow!\"", orders);
        return;
    }
    std::erase_if(deals_, [&](const auto& entry) { return entry.second.player == e.player; });
    const std::uint32_t number = ++menus_;
    orders.menus.push_back(menu_of(*shop, e.player, number, ledger_.account(e.player).balance));
    say(e.player, Where::action_bar, shop->greeting, orders);
    deals_[number] = {e.player, *shop, person->at, *person, scene.now + kDealLasts};
}

void Play::buy(const PlayerEvent& e, const Deal& deal, PlayOrders& orders) {
    if (e.x == static_cast<int>(deal.shop.goods.size())) {
        talk_next_.push_back({e.player, deal.who});
        return;
    }
    if (e.x < 0 || e.x > static_cast<int>(deal.shop.goods.size()) || before_ > deal.until) {
        return;
    }
    const Good& good = deal.shop.goods[static_cast<std::size_t>(e.x)];
    // The money is set aside first and comes back if the goods do not fit, so nothing is ever had for nothing.
    if (!ledger_.spend(e.player, good.price)) {
        say(e.player, Where::chat, std::format("\"That is {} coins, and you have {}. Come back when you have found some /work.\"", good.price, ledger_.account(e.player).balance), orders);
        return;
    }
    exchange({e.player, true, good.item, good.count, good.label, {}},
             [this, player = e.player, good](bool done, PlayOrders& out) {
                 if (done) {
                     say(player, Where::chat, std::format("{} for {} {}. You have {} left.", good.label, good.price, good.price == 1 ? "coin" : "coins", ledger_.account(player).balance), out);
                     say(player, Where::sound, "minecraft:entity.item.pickup", out);
                 } else {
                     ledger_.refund(player, good.price);
                     say(player, Where::chat, "Your pockets are full, so you kept your money.", out);
                 }
             },
             orders);
}

void Play::speak(const Somebody& who, const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    constexpr double kPause = 0.7;
    if (const auto last = spoke_.find(player); last != spoke_.end() && scene.now - last->second < kPause) {
        return;
    }
    spoke_[player] = scene.now;
    if (who.type != "villager" && who.type != "mannequin" && who.type != "wandering_trader") {
        static const std::map<std::string, std::string_view> kSounds{{"cat", "Purrr."}, {"wolf", "Woof!"}, {"cow", "Moo."}, {"sheep", "Baa."}, {"pig", "Oink."}, {"chicken", "Cluck, cluck."}, {"horse", "It snorts softly."}, {"donkey", "Hee-haw!"}, {"frog", "Ribbit."}, {"goat", "Meh-eh-eh."}, {"parrot", "\"Hello! Hello!\""}};
        const auto sound = kSounds.find(who.type);
        say(player, Where::action_bar, std::string(sound == kSounds.end() ? "It looks at you." : sound->second), orders);
        return;
    }
    Moment moment;
    moment.at = who.at;
    moment.hour = hour_;
    moment.raining = raining_;
    moment.setting = setting_at(network_, who.at.x, who.at.z);
    moment.places = &places(who.at);
    say(player, Where::chat, std::format("\"{}\"", line_for(who, moment, rng_)), orders);
}

const std::vector<KnownPlace>& Play::places(const Spot& at) {
    const RegionKey region = region_of(at.x, at.z);
    auto [found, is_new] = places_.try_emplace(region);
    if (is_new) {
        found->second = places_near(network_, region.first * region_size + 256, region.second * region_size + 256, 1);
    }
    sorted_ = found->second;
    std::ranges::stable_sort(sorted_, {}, [&](const KnownPlace& p) { return away_from(p.at, at); });
    return sorted_;
}

void Play::guide(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
    if (viewer == scene.viewers.end()) {
        return;
    }
    const auto& near = places(viewer->at);
    if (near.empty()) {
        say(player, Where::chat, "Nothing but open country around here.", orders);
        return;
    }
    const KnownPlace& first = near.front();
    const double away = away_from(first.at, viewer->at);
    std::string text = away < 200 && (first.kind == PlaceKind::city || first.kind == PlaceKind::village || first.kind == PlaceKind::capital) ? std::format("You are in {}.", first.name) : "You are out in the country.";
    text += " Near here:";
    for (std::size_t i = 0; i < near.size() && i < 7; ++i) {
        const std::string line = std::format("\n {} {}: {}", arrow(viewer->at, viewer->yaw, near[i].at), near[i].name, way_to(viewer->at, near[i].at));
        if (text.size() + line.size() < 480) {
            text += line;
        }
    }
    say(player, Where::chat, std::move(text), orders);
}

void Play::command(const PlayerEvent& e, const PlayScene& scene, PlayOrders& orders) {
    const auto space = e.text.find(' ');
    const std::string name = e.text.substr(0, space), rest = space == std::string::npos ? "" : e.text.substr(space + 1);
    if (name == "coins") {
        const Account& a = ledger_.account(e.player);
        say(e.player, Where::chat, std::format("You have {} coins. Earned so far {}, spent {}.", a.balance, a.earned, a.spent), orders);
    } else if (name == "where") {
        guide(e.player, scene, orders);
    } else if (name == "taxi") {
        taxis_.call(e.player, scene, orders);
    } else if (name == "work") {
        work_.show(e.player, orders);
    } else if (name == "sights") {
        const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
        const Account& a = ledger_.account(e.player);
        std::string text = std::format("You have seen {} sights.", a.sights.size());
        if (viewer != scene.viewers.end()) {
            int shown = 0;
            for (const KnownPlace& p : places(viewer->at)) {
                if (!a.sights.contains(p.name) && shown < 5) {
                    text += std::format("\n {} {}, {}", arrow(viewer->at, viewer->yaw, p.at), p.name, way_to(viewer->at, p.at));
                    ++shown;
                }
            }
            text += shown == 0 ? " There is nothing near that you do not know." : "";
        }
        say(e.player, Where::chat, std::move(text), orders);
    } else if (name == "guide") {
        exchange({e.player, true, "book", 1, "City guide", "guide"}, [this, player = e.player](bool done, PlayOrders& out) { say(player, Where::chat, done ? "Hold the guide and right-click to see what is near." : "Your pockets are full.", out); }, orders);
    } else if (name == "city" && rest == "ball") {
        const auto viewer = std::ranges::find(scene.viewers, e.player, &Viewer::name);
        if (viewer != scene.viewers.end()) {
            Ball& ball = balls_[e.player];
            if (ball.id != 0) {
                orders.remove.push_back(ball.id);
                orders.remove.push_back(ball.id + 1);
            }
            const double yaw = viewer->yaw * std::numbers::pi / 180;
            ball = {};
            ball.id = scene.take_ids(2);
            ball.at = {viewer->at.x - std::sin(yaw) * 1.6, viewer->at.y + 0.2, viewer->at.z + std::cos(yaw) * 1.6};
            orders.models.push_back({ball.id, ball_model_, ball.at, 0, 0});
            orders.handles.push_back({ball.id + 1, ball.at, 0.7F, 0.6F});
            say(e.player, Where::chat, "A football! Right-click to pass, left-click to shoot. Look up to lob it.", orders);
        }
    } else {
        say(e.player, Where::chat,
            "Click a parked car, bicycle, horse or boat to drive it: W A S D, space to brake, crouch to get out.\nClick somebody who drives to ask for a lift; /taxi calls a taxi.\nClick people to talk or buy, and the black button beside a lift.", orders);
        say(e.player, Where::chat, "/work earns coins, /coins counts them, /where shows what is near, /sights lists what to see, /guide gives you a guide book, /city ball drops a football.", orders);
    }
}

void Play::someone_left(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    seats_.vacate(player, orders);
    lifts_.forget(player);
    taxis_.forget(player, scene);
    work_.forget(player, orders);
    std::erase_if(deals_, [&](const auto& entry) { return entry.second.player == player; });
    keys_.erase(player);
    absent_.erase(player);
    spoke_.erase(player);
    if (const auto ball = balls_.find(player); ball != balls_.end()) {
        orders.remove.push_back(ball->second.id);
        orders.remove.push_back(ball->second.id + 1);
        balls_.erase(ball);
    }
}

// ---- Driving ----

std::vector<Body> Play::others_near(const Spot& at, ThingId except, const PlayScene& scene) const {
    constexpr double kNear = 26;
    std::vector<Body> out;
    const auto add = [&](const Body& b) {
        if (away_from(b.middle, at) < kNear) {
            out.push_back(b);
        }
    };
    for (const Vehicle& v : scene.traffic.vehicles()) {
        const Bodies b = scene.traffic.bodies(v);
        add(b.vehicle);
        if (b.trailer) {
            add(*b.trailer);
        }
    }
    for (const ParkedCar& p : scene.parked) {
        if (p.id != except) {
            add(p.body);
        }
    }
    for (const Machine& m : machines_) {
        if (m.id != except) {
            add(body_of(m.ride, fleet_.kinds[static_cast<std::size_t>(m.kind)]));
        }
    }
    for (const Somebody& p : scene.people) {
        add({p.at, 0, 1, 0, kPersonWidth, kPersonWidth});
    }
    for (const Viewer& v : scene.viewers) {
        if (seats_.find(v.name) == nullptr) {
            add({v.at, 0, 1, 0, kPersonWidth, kPersonWidth});
        }
    }
    return out;
}

void Play::get_into(const std::string& player, Machine& m, const PlayScene& scene, PlayOrders& orders) {
    const auto viewer = std::ranges::find(scene.viewers, player, &Viewer::name);
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m.kind)];
    const Handling handling = handling_of(kind);
    const Body body = body_of(m.ride, kind);
    if (viewer == scene.viewers.end() || away_from(viewer->at, body.middle) > kReach + body.length / 2 || std::abs(m.ride.speed) > kGripSpeed) {
        return;
    }
    const bool has_passenger = std::ranges::any_of(passengers_, [&](const auto& entry) { return entry.second.first == m.id; });
    std::size_t place = 0;
    while (place < handling.seats.size() && (seats_.is_taken(Carrier::machine, m.id, place) || (place == 1 && has_passenger))) {
        ++place;
    }
    if (place == handling.seats.size()) {
        say(player, Where::action_bar, "Every seat is taken.", orders);
        return;
    }
    Sitter sitter;
    sitter.seat = scene.take_ids(1);
    sitter.on = m.id;
    sitter.place = place;
    sitter.at = seat_place(handling.seats[place], body);
    sitter.yaw = yaw_of(body.along_x, body.along_z);
    sitter.since = scene.now;
    if (!seats_.sit(player, sitter, viewer->at, orders)) {
        return;
    }
    m.abandoned = 0;
    say(player, Where::action_bar, place == 0 ? std::format("You drive {}. W A S D to steer, space to brake, crouch to get out.", article(kind.name == "rider" ? "horse" : kind.name)) : "You ride along. Crouch to get out.", orders);
}

void Play::get_out(const std::string& player, const PlayScene& scene, PlayOrders& orders) {
    const Sitter sitter = *seats_.find(player);
    if (sitter.carrier == Carrier::lift) {
        lifts_.wants_out(player, orders);
        return;
    }
    if (sitter.carrier == Carrier::traffic) {
        taxis_.way_out = [&](const Body& body, double side) { return play::way_out(body, side, terrain_, others_near(body.middle, 0, scene)); };
        taxis_.wants_out(player, scene, orders);
        return;
    }
    Machine* m = machine(sitter.on);
    if (m == nullptr) {
        seats_.stand_up(player, sitter.at, sitter.yaw, orders);
        return;
    }
    if (std::abs(m->ride.speed) > 6) {
        seats_.refuge(player, sitter.at, orders);
        say(player, Where::action_bar, "Too fast! Brake first: space or S.", orders);
        return;
    }
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m->kind)];
    const Handling handling = handling_of(kind);
    const Body body = body_of(m->ride, kind);
    const double left = handling.seats[std::min(sitter.place, handling.seats.size() - 1)].left;
    const WayOut out = play::way_out(body, left < 0 ? -1 : 1, terrain_, others_near(body.middle, m->id, scene));
    seats_.stand_up(player, out.at, out.yaw, orders);
}

void Play::draw(Machine& m, PlayOrders& orders) {
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m.kind)];
    const Body b = body_of(m.ride, kind);
    const Spot at = model_place_of(kind, b);
    const float yaw = yaw_of(b.along_x, b.along_z), pitch = static_cast<float>(b.pitch);
    if (m.drawn && std::hypot(at.x - m.last.x, at.y - m.last.y, at.z - m.last.z) < 0.002 && std::abs(yaw - m.last_yaw) < 0.05F && std::abs(pitch - m.last_pitch) < 0.05F) {
        return;
    }
    if (!kind.looks.empty()) {
        if (m.drawn) {
            orders.steps.push_back({m.id, at, yaw, pitch});
        } else {
            orders.models.push_back({m.id, m.look, at, yaw, pitch});
        }
    }
    for (std::size_t i = 0; i < kind.crew.size(); ++i) {
        const Crew& member = kind.crew[i];
        if (member.role != Crew::Role::walks_ahead) {
            continue;  // the rider is the player
        }
        const ThingId id = m.id + 2 + static_cast<ThingId>(i);
        const double ahead = member.ahead - kind.middle, climb = -std::tan(b.pitch * std::numbers::pi / 180);
        const Spot beast{b.middle.x + b.along_x * ahead + b.along_z * member.left, b.middle.y + climb * ahead, b.middle.z + b.along_z * ahead - b.along_x * member.left};
        if (m.drawn) {
            orders.steps.push_back({id, beast, yaw, 0});
        } else {
            const std::string& text = member.types[static_cast<std::size_t>(m.crew_types[i])];
            const auto bar = text.find('|');
            orders.mobs.push_back({id, text.substr(0, bar), Mind::none, text.substr(bar + 1), beast, yaw});
        }
    }
    m.drawn = true;
    m.last = at;
    m.last_yaw = yaw;
    m.last_pitch = pitch;
}

void Play::remove(Machine& m, PlayOrders& orders) {
    const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m.kind)];
    for (std::size_t i = 0; i < kind.crew.size(); ++i) {
        if (kind.crew[i].role == Crew::Role::walks_ahead) {
            orders.remove.push_back(m.id + 2 + static_cast<ThingId>(i));
        }
    }
    if (!kind.looks.empty()) {
        orders.remove.push_back(m.id);
    }
}

void Play::run_machines(double seconds, const PlayScene& scene, PlayOrders& orders) {
    bodies_.clear();
    for (std::size_t i = machines_.size(); i-- > 0;) {
        Machine& m = machines_[i];
        const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(m.kind)];
        const Handling handling = handling_of(kind);
        const std::vector<std::string> aboard = seats_.on(Carrier::machine, m.id);
        const Spot here{m.ride.x, (m.ride.front_y + m.ride.rear_y) / 2, m.ride.z};
        double nearest = 1e9;
        for (const Viewer& v : scene.viewers) {
            nearest = std::min(nearest, away_from(v.at, here));
        }
        const bool lost = m.abandoned >= 1e8;
        m.abandoned = lost ? m.abandoned : aboard.empty() && nearest > kGripReach * 3 ? m.abandoned + seconds : 0;
        if (lost || (aboard.empty() && (nearest > kGone || m.abandoned > kStaysAlone))) {
            for (const std::string& player : aboard) {
                const WayOut out = play::way_out(body_of(m.ride, kind), 1, terrain_, {});
                seats_.stand_up(player, out.at, out.yaw, orders);
            }
            remove(m, orders);
            machines_.erase(machines_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        Keys keys;
        keys.jump = true;  // with nobody at the wheel the brake is on
        for (const std::string& player : aboard) {
            const Sitter& s = *seats_.find(player);
            if (s.place == 0) {
                const auto pressed = keys_.find(player);
                keys = pressed != keys_.end() ? pressed->second : Keys{};
            }
        }
        const bool moves = !aboard.empty() || std::abs(m.ride.speed) > 0.01 || m.ride.front_fall > 0 || m.ride.rear_fall > 0;
        if (moves && seconds > 0) {
            // Far enough ahead that the ground is known before the wheels get there.
            const double ahead = m.ride.speed * 0.7;
            terrain_.look_round(m.ride.x + along_x(m.ride) * ahead, m.ride.z + along_z(m.ride) * ahead, here.y, kind.length / 2 + 7, scene.now, kQuestions);
            drive(m.ride, kind, handling, keys, seconds, terrain_, others_near(here, m.id, scene));
        }
        draw(m, orders);
        const Body body = body_of(m.ride, kind);
        bodies_.push_back(body);
        const float yaw = yaw_of(body.along_x, body.along_z);
        for (const std::string& player : aboard) {
            const Sitter s = *seats_.find(player);
            seats_.move(player, seat_place(handling.seats[std::min(s.place, handling.seats.size() - 1)], body), yaw, orders);
            if (m.ride.bump > 0) {
                say(player, Where::sound, "minecraft:block.anvil.place", orders);
            }
            if (scene.whole && s.place == 0 && std::fmod(scene.now, 0.5) < 0.1 && scene.now - s.since > 4) {
                say(player, Where::action_bar, std::format("{} km/h", static_cast<int>(std::lround(std::abs(m.ride.speed) * 3.6))), orders);
            }
            if (scene.whole && std::fmod(scene.now, 2) < 0.1) {
                seats_.refuge(player, play::way_out(body, 1, terrain_, {}).at, orders);
            }
        }
        for (const auto& [seat, on] : passengers_) {
            if (on.first == m.id && work_.passenger_of(on.second) == seat && handling.seats.size() > 1) {
                orders.steps.push_back({seat, seat_place(handling.seats[1], body), yaw, 0});
            }
        }
    }
}

// Bicycles by the pavement, horses in the old town, tractors by the lanes, boats at the shore.
void Play::offer_machines(const PlayScene& scene, PlayOrders& orders) {
    // Those whose surroundings have been looked at by now.
    std::erase_if(candidates_, [&](const Candidate& c) {
        if (scene.now - c.asked < 0.35) {
            return false;
        }
        const VehicleKind& kind = fleet_.kinds[static_cast<std::size_t>(c.kind)];
        Ride ride;
        ride.x = c.at.x;
        ride.z = c.at.z;
        ride.yaw = c.yaw;
        const Terrain::Cell under = terrain_.at(c.at.x, c.at.z, c.at.y);
        const bool sea = kind.ways == only(Way::sea);
        const bool fits = sea ? under.kind == Terrain::Kind::water && under.depth >= 2 : under.kind == Terrain::Kind::ground;
        if (fits && std::abs(under.height - c.at.y) < 3) {
            ride.front_y = ride.rear_y = under.height;
            const Handling handling = handling_of(kind);
            bool level = true;
            const Body body = body_of(ride, kind);
            for (const double t : {-0.5, 0.0, 0.5}) {
                for (const double side : {-0.5, 0.5}) {
                    const Terrain::Cell cell = terrain_.at(ride.x + body.along_x * t * kind.length + body.along_z * side * kind.width, ride.z + body.along_z * t * kind.length - body.along_x * side * kind.width, under.height);
                    level = level && cell.kind == under.kind && std::abs(cell.height - under.height) < 0.3;
                }
            }
            if (level && hits(ride, kind, handling, terrain_, others_near(c.at, 0, scene)) == 0) {
                add_machine(c.kind, {ride.x, under.height, ride.z}, ride.yaw, scene.take_ids(8));
                draw(machines_.back(), orders);
                bodies_.push_back(body);
            }
        }
        return true;
    });
    if (scene.now < offer_again_ || static_cast<int>(machines_.size()) >= kOffersAll) {
        return;
    }
    offer_again_ = scene.now + 0.5;
    const auto pick_kind = [&](auto suits) -> int {
        double total = 0;
        std::vector<double> weights;
        for (const VehicleKind& kind : fleet_.kinds) {
            total += suits(kind) ? 1 : 0;
            weights.push_back(total);
        }
        return total == 0 ? -1 : static_cast<int>(std::ranges::upper_bound(weights, rng_.unit() * total) - weights.begin());
    };
    const auto nobody_looks = [&](const Spot& at) {
        return std::ranges::all_of(scene.viewers, [&](const Viewer& v) {
            const double away = away_from(v.at, at), yaw = v.yaw * std::numbers::pi / 180;
            return away > 10 && (away > 40 || (-std::sin(yaw) * (at.x - v.at.x) + std::cos(yaw) * (at.z - v.at.z)) / away < 0.4);
        });
    };
    for (const Viewer& viewer : scene.viewers) {
        const auto near = std::ranges::count_if(machines_, [&](const Machine& m) { return away_from({m.ride.x, 0, m.ride.z}, viewer.at) < kOffersTo; });
        if (near >= kOffersEach || !scene.is_built(viewer.at.x, viewer.at.z)) {
            continue;
        }
        const Setting setting = setting_at(network_, viewer.at.x, viewer.at.z);
        // A boat, if there is deep water close to land.
        const double angle = rng_.range(0, 2 * std::numbers::pi), away = rng_.range(kOffersFrom, kOffersTo);
        const Spot wet{viewer.at.x + std::cos(angle) * away, sea_level + 1.0, viewer.at.z + std::sin(angle) * away};
        const auto boats = std::ranges::count_if(machines_, [&](const Machine& m) { return fleet_.kinds[static_cast<std::size_t>(m.kind)].ways == only(Way::sea); });
        if (boats < 3 && std::abs(viewer.at.y - wet.y) < 20 && nobody_looks(wet) && network_.atlas().ground(wet.x, wet.z) < sea_level - 2 && scene.is_built(wet.x, wet.z)) {
            double shore = 0;
            for (int turn = 0; turn < 8; ++turn) {
                shore = std::max(shore, network_.atlas().ground(wet.x + std::cos(turn * 0.785) * 11, wet.z + std::sin(turn * 0.785) * 11));
            }
            const int kind = pick_kind([](const VehicleKind& k) { return k.ways == only(Way::sea) && k.length <= 10; });
            if (shore > sea_level && kind >= 0) {
                candidates_.push_back({kind, wet, angle + 1.2, scene.now});
                terrain_.look_round(wet.x, wet.z, wet.y, 7, scene.now, kQuestions);
                continue;
            }
        }
        // Along the ways where people walk.
        const RegionKey region = region_of(viewer.at.x, viewer.at.z);
        const auto& stretches = scene.walkways.stretches(region);
        for (int tries = 0; tries < 12 && !stretches.empty(); ++tries) {
            const Stretch& s = stretches[static_cast<std::size_t>(rng_.pick(0, static_cast<int>(stretches.size()) - 1))];
            const double distance = away_from(s.middle, viewer.at);
            const Walkway& way = scene.walkways.all()[static_cast<std::size_t>(s.lane)];
            if (distance < kOffersFrom || distance > kOffersTo || way.junction >= 0) {
                continue;
            }
            const int kind = setting == Setting::old_town ? pick_kind([](const VehicleKind& k) { return k.looks.empty(); })
                             : setting == Setting::city   ? pick_kind([](const VehicleKind& k) { return k.seat_y > 0 && k.length < 3 && !k.looks.empty(); })
                                                          : pick_kind([](const VehicleKind& k) { return k.seat_y > 0 && k.length < 5 && !k.looks.empty() && k.uses(Way::dirt); });
            if (kind < 0) {
                break;
            }
            const Pose pose = way.path.at(rng_.range(s.from, s.to));
            const double aside = (fleet_.kinds[static_cast<std::size_t>(kind)].width / 2 + 0.9) * (rng_.chance(0.5) ? 1 : -1);
            const Spot at{pose.at.x - pose.along_z * aside, pose.at.y, pose.at.z + pose.along_x * aside};
            const bool crowded = std::ranges::any_of(machines_, [&](const Machine& m) { return away_from({m.ride.x, 0, m.ride.z}, at) < 9; });
            if (crowded || !nobody_looks(at) || scene.on_roadway(at.x, at.z)) {
                continue;
            }
            candidates_.push_back({kind, at, std::atan2(-pose.along_x, pose.along_z), scene.now});
            terrain_.look_round(at.x, at.z, at.y, 4, scene.now, kQuestions);
            break;
        }
    }
}

// What is drawn from blocks cannot be clicked, so invisible handles are laid over whatever a player could reach.
void Play::run_grips(const PlayScene& scene, PlayOrders& orders) {
    std::set<ThingId> wanted;
    const auto hold = [&](ThingId of, const Body& b, double height) {
        const double width = std::min(b.width + 0.3, 3.0);
        const bool near = std::ranges::any_of(scene.viewers, [&](const Viewer& v) { return seats_.find(v.name) == nullptr && away_from(v.at, b.middle) < kGripReach + b.length / 2 && std::abs(v.at.y - b.middle.y) < 6; });
        if (!near) {
            return;
        }
        wanted.insert(of);
        const int count = std::max(1, static_cast<int>(std::ceil(b.length / width)));
        std::vector<Spot> at;
        for (int i = 0; i < count; ++i) {
            const double ahead = count == 1 ? 0 : (b.length - width) * (static_cast<double>(i) / (count - 1) - 0.5);
            at.push_back({b.middle.x + b.along_x * ahead, b.middle.y, b.middle.z + b.along_z * ahead});
        }
        auto [found, is_new] = grips_.try_emplace(of);
        Grip& grip = found->second;
        if (is_new) {
            grip.of = of;
            grip.first = scene.take_ids(static_cast<ThingId>(count));
            for (std::size_t i = 0; i < at.size(); ++i) {
                orders.handles.push_back({grip.first + static_cast<ThingId>(i), at[i], static_cast<float>(width), static_cast<float>(std::clamp(height, 0.8, 4.0))});
            }
        } else {
            for (std::size_t i = 0; i < at.size(); ++i) {
                if (away_from(at[i], grip.at[i]) > 0.05 || std::abs(at[i].y - grip.at[i].y) > 0.05) {
                    orders.steps.push_back({grip.first + static_cast<ThingId>(i), at[i], 0, 0});
                }
            }
        }
        grip.at = std::move(at);
    };
    const auto height_of = [&](int kind) { return fleet_.kinds[static_cast<std::size_t>(kind)].height; };
    for (const Machine& m : machines_) {
        if (std::abs(m.ride.speed) < kGripSpeed) {
            hold(m.id, body_of(m.ride, fleet_.kinds[static_cast<std::size_t>(m.kind)]), height_of(m.kind));
        }
    }
    for (const ParkedCar& p : scene.parked) {
        hold(p.id, p.body, height_of(p.kind));
    }
    for (const Vehicle& v : scene.traffic.vehicles()) {
        if (v.speed < kGripSpeed && fleet_.kinds[static_cast<std::size_t>(v.kind)].crew.empty()) {
            hold(v.id, scene.traffic.bodies(v).vehicle, height_of(v.kind));
        }
    }
    std::erase_if(grips_, [&](const auto& entry) {
        const Grip& grip = entry.second;
        if (wanted.contains(grip.of)) {
            return false;
        }
        for (std::size_t i = 0; i < grip.at.size(); ++i) {
            orders.remove.push_back(grip.first + static_cast<ThingId>(i));
        }
        return true;
    });
}

void Play::run_ball(double seconds, const PlayScene& scene, PlayOrders& orders) {
    constexpr double kGravity = 18, kBounce = 0.55, kRadius = 0.2;
    for (auto it = balls_.begin(); it != balls_.end();) {
        Ball& b = it->second;
        b.idle += seconds;
        const bool alone = std::ranges::none_of(scene.viewers, [&](const Viewer& v) { return away_from(v.at, b.at) < 60; });
        if (alone || b.idle > 300) {
            orders.remove.push_back(b.id);
            orders.remove.push_back(b.id + 1);
            it = balls_.erase(it);
            continue;
        }
        terrain_.look_round(b.at.x + b.vx * 0.4, b.at.z + b.vz * 0.4, b.at.y, 5, scene.now, 60);
        const auto floor_at = [&](double x, double z) -> std::optional<double> {
            const Terrain::Cell cell = terrain_.at(x, z, b.at.y);
            if (cell.kind == Terrain::Kind::ground || cell.kind == Terrain::Kind::water) {
                return cell.height;
            }
            return std::nullopt;
        };
        const auto wall = [&](double x, double z) {
            const auto floor = floor_at(x, z);
            return !floor || *floor > b.at.y + 0.3;
        };
        const Spot was = b.at;
        // In parts so small that it cannot leap over a wall.
        const int parts = std::max(1, static_cast<int>(std::ceil(std::hypot(b.vx, b.vz) * seconds / 0.3)));
        for (int i = 0; i < parts; ++i) {
            const double t = seconds / parts;
            if (const double x = b.at.x + b.vx * t; wall(x + std::copysign(kRadius, b.vx), b.at.z)) {
                b.vx *= -kBounce;
            } else {
                b.at.x = x;
            }
            if (const double z = b.at.z + b.vz * t; wall(b.at.x, z + std::copysign(kRadius, b.vz))) {
                b.vz *= -kBounce;
            } else {
                b.at.z = z;
            }
            b.vy -= kGravity * t;
            b.at.y += b.vy * t;
            const double floor = floor_at(b.at.x, b.at.z).value_or(b.at.y);
            if (b.at.y <= floor) {
                b.at.y = floor;
                b.vy = b.vy < -2.5 ? -b.vy * kBounce : 0;
                const double drag = std::max(0.0, 1 - 1.1 * t);
                b.vx *= drag;
                b.vz *= drag;
            }
        }
        if (std::hypot(b.vx, b.vz) < 0.15) {
            b.vx = b.vz = 0;
        }
        if (std::hypot(b.at.x - was.x, b.at.y - was.y, b.at.z - was.z) > 0.003 && !std::ranges::contains(orders.models, b.id, &SpawnModel::id)) {
            b.turn += std::hypot(b.at.x - was.x, b.at.z - was.z) * 160;
            orders.steps.push_back({b.id, b.at, static_cast<float>(std::remainder(b.turn, 360.0)), 0});
            orders.steps.push_back({b.id + 1, b.at, 0, 0});
        }
        ++it;
    }
}

// ---- Sights ----

void Play::look_about(const PlayScene& scene, PlayOrders& orders) {
    for (const auto& [player, who] : std::exchange(talk_next_, {})) {
        speak(who, player, scene, orders);
    }
    if (scene.now < look_again_) {
        return;
    }
    constexpr Coins kFinderPay = 5;
    look_again_ = scene.now + 1.5;
    for (const Viewer& v : scene.viewers) {
        if (!scene.is_built(v.at.x, v.at.z)) {
            continue;
        }
        for (const KnownPlace& p : places(v.at)) {
            const double away = away_from(p.at, v.at);
            if (away > 60) {
                break;  // nearest first
            }
            if (away < p.reach && ledger_.see(v.name, p.name)) {
                ledger_.earn(v.name, kFinderPay);
                say(v.name, Where::title, std::format("{}\nA new sight: +{} coins", p.name, kFinderPay), orders);
                break;
            }
        }
    }
    std::erase_if(deals_, [&](const auto& entry) { return entry.second.until < scene.now; });
}

std::string Play::summary() const {
    int driving = 0, riding = 0, lifted = 0;
    for (const auto& [player, s] : seats_.all()) {
        ++(s.carrier == Carrier::machine ? driving : s.carrier == Carrier::traffic ? riding : lifted);
    }
    return std::format("{} players drive, {} are driven, {} in lifts; {} things to drive", driving, riding, lifted, machines_.size());
}

}  // namespace play
