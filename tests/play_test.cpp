// What players can do, with pretend players and a stand-in for the server that is as strict as the real one.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <numbers>
#include <set>
#include <string>

#include "building/lift.hpp"
#include "check.hpp"
#include "life/life.hpp"
#include "play/play.hpp"

namespace {

using namespace play;

constexpr double kStep = 0.05;

// ---- The rules of driving alone, on ground made up for each test ----

using Land = std::function<Ground(int, int)>;
Ground flat_road(int, int) { return {GroundKind::ground, 65, 0, true, "gray_concrete"}; }

const Fleet& fleet() {
    static const Fleet made = with_play_models(make_fleet());
    return made;
}
int kind_named(std::string_view name) {
    const auto found = std::ranges::find(fleet().kinds, name, &VehicleKind::name);
    CHECK(found != fleet().kinds.end());
    return static_cast<int>(found - fleet().kinds.begin());
}

struct Course {
    Land land;
    const VehicleKind& kind;
    Handling handling;
    Terrain terrain;
    Ride ride;
    double now = 0;
    double furthest_drop = 0, highest_jump = 0, top = 0;

    Course(Land made, std::string_view name) : land(std::move(made)), kind(fleet().kinds[static_cast<std::size_t>(kind_named(name))]), handling(handling_of(kind)) {
        ride.front_y = ride.rear_y = land(0, 0).height;
        look();
    }
    void look() {
        terrain.look_round(ride.x + along_x(ride) * ride.speed * 0.7, ride.z + along_z(ride) * ride.speed * 0.7, ride.front_y, 12, now, 1000);
        std::vector<Ground> answers;
        for (const GroundQuestion& q : terrain.take_questions()) {
            answers.push_back(land(q.x, q.z));
        }
        terrain.hear(answers, now);
    }
    void go(const Keys& keys, double seconds, std::vector<Body> others = {}) {
        for (double t = 0; t < seconds; t += kStep) {
            const Ride before = ride;
            drive(ride, kind, handling, keys, kStep, terrain, others);
            now += kStep;
            look();
            top = std::max(top, std::abs(ride.speed));
            CHECK(std::isfinite(ride.x) && std::isfinite(ride.z) && std::isfinite(ride.front_y) && std::isfinite(ride.yaw));
            CHECK(std::hypot(ride.x - before.x, ride.z - before.z) <= handling.top_speed * 1.2 * kStep + 0.01);
            // Never inside anything.
            CHECK(hits(ride, kind, handling, terrain, others) == 0);
        }
    }
};

Keys pressing(std::string_view which) {
    Keys k;
    k.forward = which.contains('w');
    k.back = which.contains('s');
    k.left = which.contains('a');
    k.right = which.contains('d');
    k.jump = which.contains('_');
    return k;
}

void cars_start_steer_brake_and_reverse() {
    Course c(flat_road, "saloon");
    c.go(pressing("w"), 6);
    CHECK(c.ride.z > 40 && std::abs(c.ride.x) < 1e-6);
    CHECK(c.ride.speed > c.handling.top_speed * 0.8 && c.top <= c.handling.top_speed * 1.06);
    const double fast = c.ride.speed, at = c.ride.z;
    c.go(pressing("s"), fast / c.handling.brake + 0.1);
    CHECK(c.ride.speed < 1 && c.ride.z - at < fast * fast / c.handling.brake);
    c.go(pressing("s"), 2);
    CHECK(c.ride.speed < -1);
    c.go(pressing("_"), 1);
    CHECK(c.ride.speed == 0);
    // To the right of south is west.
    c.go(pressing("wd"), 1.5);
    CHECK(c.ride.x < -0.3);
    const double turned = c.ride.yaw;
    c.go(pressing("wa"), 3);
    CHECK(c.ride.yaw < turned);
    c.go(pressing(""), 20);
    CHECK(c.ride.speed == 0);
}

void walls_stop_everything_at_any_speed() {
    for (const VehicleKind& kind : fleet().kinds) {
        if (kind.ways == only(Way::sea)) {
            continue;
        }
        for (const double angle : {0.0, 0.3, 0.8, 1.3}) {
            // One block thick, so that anything fast could leap over it.
            Course c([](int, int z) { return Ground{z == 60 ? GroundKind::none : GroundKind::ground, 65, 0, true, "gray_concrete"}; }, kind.name);
            c.ride.yaw = angle;
            for (int i = 0; i < 40; ++i) {
                c.go(pressing(i % 7 == 6 ? "wa" : i % 5 == 4 ? "wd" : "w"), 0.5);
            }
            CHECK(c.ride.z < 60);
        }
    }
}

void kerbs_and_slopes_are_taken_and_houses_are_not() {
    Course kerb([](int, int z) { return Ground{GroundKind::ground, z > 10 ? 65.5F : 65.0F, 0, true, "stone"}; }, "saloon");
    kerb.go(pressing("w"), 4);
    CHECK(kerb.ride.z > 14 && std::abs(kerb.ride.front_y - 65.5) < 0.01 && std::abs(kerb.ride.rear_y - 65.5) < 0.01);
    Course hill([](int, int z) { return Ground{GroundKind::ground, static_cast<float>(65 + std::clamp(z / 3, 0, 12)), 0, true, "gray_concrete"}; }, "saloon");
    hill.go(pressing("w"), 8);
    CHECK(hill.ride.z > 40 && std::abs(hill.ride.front_y - 77) < 0.01);
    Course step([](int, int z) { return Ground{GroundKind::ground, z > 10 ? 67.0F : 65.0F, 0, true, "stone"}; }, "saloon");
    step.go(pressing("w"), 5);
    CHECK(step.ride.z < 10 && step.ride.speed == 0);
    // Down a cliff it falls, and lands.
    Course cliff([](int, int z) { return Ground{GroundKind::ground, z > 10 ? 55.0F : 65.0F, 0, true, "stone"}; }, "saloon");
    cliff.go(pressing("w"), 5);
    CHECK(cliff.ride.z > 14 && std::abs(cliff.ride.front_y - 55) < 0.01 && std::abs(cliff.ride.rear_y - 55) < 0.01);
}

void cars_stay_out_of_the_water_and_boats_in_it() {
    const Land shore = [](int, int z) { return z > 20 ? Ground{GroundKind::water, 63, 5, true, "water"} : Ground{GroundKind::ground, 63, 0, true, "sand"}; };
    Course car(shore, "saloon");
    car.go(pressing("w"), 8);
    CHECK(car.ride.z < 21);
    Course boat([&](int x, int z) { return shore(x, z + 60); }, "fishing boat");
    boat.go(pressing("w"), 6);
    CHECK(boat.ride.z > 15 && boat.ride.front_y == 63);
    boat.ride.yaw = std::numbers::pi;
    boat.go(pressing("w"), 30);
    CHECK(boat.ride.z > -40);
}

void what_is_unknown_is_a_wall() {
    Course c([](int, int z) { return Ground{z > 30 ? GroundKind::not_loaded : GroundKind::ground, 65, 0, false, "stone"}; }, "sports car");
    c.go(pressing("w"), 6);
    CHECK(c.ride.z < 31);
}

void others_are_not_driven_through() {
    Course c(flat_road, "sports car");
    const std::vector<Body> others{{{0, 65, 40}, 1, 0, 0, 4, 2}};
    c.go(pressing("w"), 5, others);
    CHECK(c.ride.z < 40);
}

void nobody_gets_out_into_a_wall() {
    // Alleys of every width, dead ends, water beside the door; at many angles.
    Rng rng(5);
    int beside = 0;
    for (int n = 0; n < 400; ++n) {
        std::set<std::pair<int, int>> walls, water;
        for (int i = 0; i < 90; ++i) {
            (i % 3 == 0 ? water : walls).insert({rng.pick(-8, 8), rng.pick(-8, 8)});
        }
        const Land land = [&](int x, int z) {
            return walls.contains({x, z}) ? Ground{GroundKind::none, 65, 0, false, "stone"} : water.contains({x, z}) ? Ground{GroundKind::water, 65, 4, false, "water"} : Ground{GroundKind::ground, 65, 0, false, "stone"};
        };
        Course c(land, "hatchback");
        c.ride.yaw = rng.range(-3, 3);
        if (hits(c.ride, c.kind, c.handling, c.terrain, {}) != 0) {
            continue;
        }
        const Body body = body_of(c.ride, c.kind);
        const WayOut out = way_out(body, n % 2 == 0 ? 1 : -1, c.terrain, {});
        for (const double ox : {-0.3, 0.3}) {
            for (const double oz : {-0.3, 0.3}) {
                CHECK(!walls.contains({static_cast<int>(std::floor(out.at.x + ox)), static_cast<int>(std::floor(out.at.z + oz))}));
            }
        }
        beside += std::hypot(out.at.x, out.at.z) > 0.5 ? 1 : 0;
    }
    CHECK(beside > 10);
}

// ---- Money ----

void money_never_comes_from_nothing() {
    Ledger ledger;
    CHECK(ledger.account("ann").balance == Ledger::kPocketMoney);
    CHECK(!ledger.spend("ann", Ledger::kPocketMoney + 1) && !ledger.spend("ann", -5));
    CHECK(ledger.earn("ann", -5) == 0 && ledger.earn("ann", 1'000'000) <= Ledger::kMostAtOnce);
    ledger.refund("bob", 100);  // who has spent nothing gets nothing back
    CHECK(ledger.account("bob").balance == Ledger::kPocketMoney);
    Rng rng(1);
    for (int i = 0; i < 20000; ++i) {
        const std::string who(1, static_cast<char>('a' + rng.pick(0, 5)));
        const Coins amount = rng.pick(-20, 90);
        switch (rng.pick(0, 2)) {
            case 0: ledger.earn(who, amount); break;
            case 1: ledger.spend(who, amount); break;
            default: ledger.refund(who, amount); break;
        }
        CHECK(ledger.balanced());
    }
    CHECK(ledger.see("ann", "The Old Bridge") && !ledger.see("ann", "The Old Bridge"));
    Ledger again;
    CHECK(Ledger::read(ledger.to_text(), again) && again.to_text() == ledger.to_text());
    for (const std::string_view bad : {"nonsense\n", "ann 5\n", "ann\t10\t5\t5\n"}) {
        Ledger untouched = again;
        CHECK(!Ledger::read(bad, untouched) && untouched.to_text() == again.to_text());
    }
    const std::string path = (std::filesystem::temp_directory_path() / ("mc_world_coins_" + std::to_string(reinterpret_cast<std::uintptr_t>(&ledger)))).string();
    CHECK(!load_ledger(path, again));
    save_ledger(path, ledger);
    save_ledger(path, ledger);
    Ledger third;
    CHECK(load_ledger(path, third) && third.to_text() == ledger.to_text());
    std::ofstream(path) << "broken";
    CHECK(throws<std::exception>([&] { load_ledger(path, third); }));
    std::filesystem::remove(path);
}

// ---- Everything together ----

struct Pretend {
    Spot at;
    float yaw = 0;
    ThingId seat = 0;
    Spot refuge;
    std::string keys;
    std::map<std::string, int> pockets;
    bool pockets_full = false;
    std::optional<Menu> menu;
    std::vector<std::string> heard;
};

// Does what the plugin does, and stops the test where the plugin would refuse.
struct PlayServer {
    Life& life;
    Land land;
    std::map<ThingId, Spot> things;
    std::map<std::string, Pretend> players;
    std::vector<PlayerEvent> events;
    std::vector<FoundBlock> blocks;
    std::map<std::tuple<int, int, int>, bool> doors;
    std::vector<SetDown> journeys;
    int set_downs = 0;

    void obey_removal(ThingId id) {
        CHECK(things.erase(id) == 1);
        for (auto& [name, p] : players) {
            if (p.seat == id) {  // the seat went without a word, so they are put where it is safe
                p.seat = 0;
                p.at = p.refuge;
            }
        }
    }

    PlayNews carry_out(const PlayOrders& o) {
        PlayNews news;
        for (const GroundQuestion& q : o.questions) {
            news.grounds.push_back(land(q.x, q.z));
        }
        for (const Search& s : o.searches) {
            CHECK((s.x1 - s.x0 + 1L) * (s.y1 - s.y0 + 1L) * (s.z1 - s.z0 + 1L) <= 32768);
            std::vector<FoundBlock> found;
            for (const FoundBlock& b : blocks) {
                if (b.x >= s.x0 && b.x <= s.x1 && b.y >= s.y0 && b.y <= s.y1 && b.z >= s.z0 && b.z <= s.z1) {
                    found.push_back(b);
                }
            }
            CHECK(found.size() <= 256);
            news.found.push_back(std::move(found));
        }
        for (const SetDown& d : o.set_downs) {
            ++set_downs;
            if (const auto p = players.find(d.player); p != players.end()) {
                p->second.seat = 0;
                p->second.at = d.at;
            }
        }
        for (const ThingId id : o.remove) {
            obey_removal(id);
        }
        for (const SpawnModel& m : o.models) {
            CHECK(m.model < life.fleet().models.size() && things.emplace(m.id, m.at).second);
            news.models.push_back(true);
        }
        for (const SpawnMob& m : o.mobs) {
            CHECK(things.emplace(m.id, m.at).second);
            news.mobs.push_back(true);
        }
        for (const Handle& h : o.handles) {
            CHECK(h.width > 0 && h.width <= 8 && h.height > 0 && h.height <= 8 && things.emplace(h.id, h.at).second);
            news.handles.push_back(true);
        }
        for (const Step& s : o.steps) {
            CHECK(things.contains(s.id) && std::isfinite(s.to.x + s.to.y + s.to.z) && std::abs(s.yaw) <= 180.01F && std::abs(s.pitch) <= 90);
            things.at(s.id) = s.to;
            news.steps.push_back(true);
        }
        for (const Seating& s : o.seats) {
            CHECK(things.contains(s.on));
            const auto p = players.find(s.player);
            if (p != players.end()) {
                p->second.seat = s.on;
                p->second.refuge = s.refuge;
            }
            news.seats.push_back(p != players.end());
        }
        for (const DoorOrder& d : o.doors) {
            doors[{d.x, d.y, d.z}] = d.open;
        }
        for (const Exchange& e : o.exchanges) {
            CHECK(e.count >= 1 && e.count <= 64 && !e.item.empty());
            const auto p = players.find(e.player);
            bool done = false;
            if (p != players.end()) {
                int& have = p->second.pockets[e.label.empty() ? e.item : e.label];
                done = e.gives ? !p->second.pockets_full : have >= e.count;
                have += done ? (e.gives ? e.count : -e.count) : 0;
            }
            news.exchanges.push_back(done);
        }
        for (const Words& w : o.words) {
            CHECK(!w.text.empty() && w.text.size() <= 512);
            if (const auto p = players.find(w.player); p != players.end() && w.where != Where::sound) {
                p->second.heard.push_back(w.text);
            }
        }
        for (const Menu& m : o.menus) {
            CHECK(!m.choices.empty() && m.choices.size() <= 54 && m.title.size() <= 128);
            if (const auto p = players.find(m.player); p != players.end()) {
                p->second.menu = m;
            }
            news.menus.push_back(players.contains(m.player));
        }
        for (const SetDown& j : o.journeys) {
            journeys.push_back(j);
            news.journeys.push_back(players.contains(j.player));
        }
        for (auto& [name, p] : players) {
            if (p.seat != 0) {
                p.at = {things.at(p.seat).x, things.at(p.seat).y - 0.6, things.at(p.seat).z};
                Keys k = pressing(p.keys);
                k.player = name;
                k.thing = p.seat;
                news.keys.push_back(k);
            }
        }
        news.events = std::exchange(events, {});
        return news;
    }
};

struct Town {
    Life life;
    PlayServer server;
    Answers answers;
    double real_ground(double x, double z) const { return life.network().atlas().ground(x, z); }

    explicit Town(std::uint64_t seed, Land land) : life(seed), server{life, std::move(land), {}, {}, {}, {}, {}, {}} {}

    std::vector<Viewer> viewers() const {
        std::vector<Viewer> out;
        for (const auto& [name, p] : server.players) {
            out.push_back({name, p.at, p.yaw, 0});
        }
        return out;
    }
    void whole_step() {
        const Orders o = life.step(answers);
        const PlayOrders play = life.take_play_orders();
        life.hear_play(server.carry_out(play));
        answers = {};
        for (const GroundQuestion& q : o.questions) {
            answers.grounds.push_back(server.land(q.x, q.z));
        }
        for (const ThingId id : o.remove) {
            server.obey_removal(id);
        }
        for (const SpawnModel& m : o.models) {
            CHECK(server.things.emplace(m.id, m.at).second);
            answers.models.push_back(true);
        }
        for (const SpawnMob& m : o.mobs) {
            CHECK(server.things.emplace(m.id, m.at).second);
            answers.mobs.push_back(true);
        }
        for (const Step& s : o.steps) {
            CHECK(server.things.contains(s.id));
            server.things.at(s.id) = s.to;
            answers.steps.push_back(true);
        }
        for (const Walk& w : o.walks) {
            CHECK(server.things.contains(w.id));
            server.things.at(w.id) = w.to;
            answers.walks.push_back(true);
        }
        for (const ThingId id : o.where) {
            const bool there = server.things.contains(id);
            answers.places.push_back({there ? Presence::there : Presence::gone, there ? server.things.at(id) : Spot{}});
        }
        answers.viewers = viewers();
    }
    void step() {
        whole_step();
        if (life.play().is_quick()) {
            life.play_half_step();
            life.hear_play(server.carry_out(life.take_play_orders()));
        }
    }
    void run(double seconds) {
        for (double t = 0; t < seconds; t += 0.1) {
            step();
            CHECK(life.play().ledger().balanced());
        }
    }
    bool run_until(const std::function<bool()>& done, double seconds) {
        for (double t = 0; t < seconds && !done(); t += 0.1) {
            step();
        }
        return done();
    }
    void event(Happening what, const std::string& player, ThingId thing = 0, int x = 0, std::string text = {}) {
        PlayerEvent e{what, player};
        e.thing = thing;
        e.x = x;
        e.text = std::move(text);
        server.events.push_back(std::move(e));
    }
};

Town desert(std::uint64_t seed = 11) {
    // Far out, where nothing but the test itself happens.
    return Town(seed, flat_road);
}
constexpr double kFarX = 1300, kFarZ = 300;

void add_player(Town& town, const std::string& name, Spot at) {
    town.server.players[name].at = at;
    town.event(Happening::joined, name);
}

// Finds the machine's handle by asking the server's things right under it.
ThingId grip_of(Town& town, const Machine& m) {
    // Handles are the only things exactly at the ground in the middle line of a machine.
    ThingId best = 0;
    double nearest = 2.5;
    for (const auto& [id, spot] : town.server.things) {
        const double away = std::hypot(spot.x - m.ride.x, spot.z - m.ride.z);
        if (away < nearest && id != m.id && std::abs(spot.y - m.ride.front_y) < 0.01) {
            nearest = away;
            best = id;
        }
    }
    return best;
}

ThingId put_car(Town& town, std::string_view kind, const Spot& at, double yaw = 0) {
    static ThingId next = 4'000'000;  // far above those that Life gives out
    next += 8;
    town.life.play().add_machine(kind_named(kind), at, yaw, next);
    return next;
}
const Machine& car(Town& town, ThingId id) {
    const auto m = std::ranges::find(town.life.play().machines(), id, &Machine::id);
    CHECK(m != town.life.play().machines().end());
    return *m;
}

void enter(Town& town, const std::string& who, ThingId id) {
    const ThingId grip = grip_of(town, car(town, id));
    CHECK(grip != 0);
    town.event(Happening::clicked_thing, who, grip);
    town.run(0.4);
}

void a_car_can_be_driven_and_left() {
    Town town = desert();
    add_player(town, "ann", {kFarX + 3, 65, kFarZ});
    const ThingId id = put_car(town, "saloon", {kFarX, 65, kFarZ});
    town.run(1);
    enter(town, "ann", id);
    Pretend& ann = town.server.players.at("ann");
    CHECK(ann.seat != 0 && town.life.play().is_quick());
    ann.keys = "w";
    const Spot start = ann.at;
    CHECK(town.run_until([&] { return std::hypot(ann.at.x - start.x, ann.at.z - start.z) > 50; }, 30));
    // At speed the wish to get out has to wait.
    const ThingId seat = ann.seat;
    town.event(Happening::wants_out, "ann", seat);
    town.run(0.3);
    CHECK(ann.seat == seat);
    ann.keys = "_";
    town.run(2.5);
    town.event(Happening::wants_out, "ann", seat);
    town.run(0.4);
    CHECK(ann.seat == 0 && !town.server.things.contains(seat));
    const Body body = body_of(car(town, id).ride, fleet().kinds[static_cast<std::size_t>(car(town, id).kind)]);
    CHECK(!touch(body, {ann.at, 0, 1, 0, 0.6, 0.6}));
    // Still there, and it can be used again.
    enter(town, "ann", id);
    CHECK(ann.seat != 0);
}

void two_share_a_car_and_one_may_vanish() {
    Town town = desert();
    add_player(town, "ann", {kFarX + 3, 65, kFarZ});
    add_player(town, "bob", {kFarX - 3, 65, kFarZ});
    const ThingId id = put_car(town, "saloon", {kFarX, 65, kFarZ});
    town.run(1);
    enter(town, "ann", id);
    enter(town, "bob", id);
    Pretend& ann = town.server.players.at("ann");
    Pretend& bob = town.server.players.at("bob");
    CHECK(ann.seat != 0 && bob.seat != 0 && ann.seat != bob.seat);
    bob.keys = "s";  // a passenger has no say
    ann.keys = "w";
    town.run(3);
    CHECK(car(town, id).ride.speed > 3);
    CHECK(std::hypot(ann.at.x - bob.at.x, ann.at.z - bob.at.z) < 2);
    // The driver's connection breaks. The car must stop by itself, and the passenger can get out.
    const ThingId seat = ann.seat;
    town.server.players.erase("ann");
    town.event(Happening::left, "ann");
    town.run(3);
    CHECK(!town.server.things.contains(seat) && car(town, id).ride.speed == 0);
    town.event(Happening::wants_out, "bob", bob.seat);
    town.run(0.4);
    CHECK(bob.seat == 0);
    // Another vanishes without any word.
    enter(town, "bob", id);
    CHECK(bob.seat != 0);
    const ThingId second = bob.seat;
    town.server.players.erase("bob");
    town.run(4);
    CHECK(!town.server.things.contains(second) && town.life.play().seats().all().empty());
}

LiftPlan lift_plan() {
    LiftPlan plan{1300, 300, Dir::south, -1, {}, 0};
    for (int f = 0; f < 12; ++f) {
        plan.floors.push_back(64 + (f == 0 ? 0 : 6 + 4 * (f - 1)));
    }
    plan.top = plan.floors.back() + 3;
    return plan;
}

std::vector<FoundBlock> blocks_of(const World& world, const LiftPlan& plan) {
    std::vector<FoundBlock> found;
    for (int x = plan.x - 6; x <= plan.x + 6; ++x) {
        for (int z = plan.z - 6; z <= plan.z + 6; ++z) {
            for (int y = 60; y < 130; ++y) {
                const std::string& state = world.state(world.get(x, y, z));
                if (state.contains("iron_door") || state.contains("blackstone_button")) {
                    found.push_back({x, y, z, state.substr(std::string_view("minecraft:").size())});
                }
            }
        }
    }
    return found;
}

void lifts_are_recognised_whichever_way_they_face() {
    for (const Dir out : all_dirs) {
        for (const int side : {1, -1}) {
            World world(2, 0);
            LiftPlan plan = lift_plan();
            plan.out = out;
            plan.doors = side;
            build_lift(world, plan);
            const auto found = blocks_of(world, plan);
            const int bx = plan.x + dx(out), bz = plan.z + dz(out);
            const auto button = std::ranges::find_if(found, [](const FoundBlock& b) { return is_lift_button(b.state); });
            CHECK(button != found.end() && button->x == bx && button->z == bz);
            const auto shaft = read_lift(bx, bz, button->state, found);
            CHECK(shaft && shaft->floors.size() == plan.floors.size() && shaft->doors.size() == 2 * plan.floors.size());
            // The cabin is in the open shaft, and one waits where nothing is in the way.
            for (std::size_t f = 0; f < shaft->floors.size(); ++f) {
                CHECK(shaft->floors[f] == plan.floors[f] + 1);
                for (const double ox : {-0.9, 0.9}) {
                    for (const double oz : {-0.9, 0.9}) {
                        CHECK(world.get(static_cast<int>(std::floor(shaft->cabin_x + ox)), shaft->floors[f], static_cast<int>(std::floor(shaft->cabin_z + oz))) == air);
                    }
                }
                const Spot wait = shaft->landing(static_cast<int>(f));
                const LiftFootprint all = footprint(plan);
                CHECK(wait.x > all.x0 && wait.x < all.x1 + 1 && wait.z > all.z0 && wait.z < all.z1 + 1);
                CHECK(world.get(static_cast<int>(std::floor(wait.x)), shaft->floors[f], static_cast<int>(std::floor(wait.z))) == air);
            }
        }
    }
    CHECK(!read_lift(0, 0, "polished_blackstone_button[face=wall,facing=south]", {{0, 65, 0, "polished_blackstone_button[face=wall,facing=south]"}}));
}

struct LiftTown {
    Town town = desert();
    LiftPlan plan = lift_plan();
    LiftTown() {
        World world(2, 0);
        build_lift(world, plan);
        town.server.blocks = blocks_of(world, plan);
        add_player(town, "ann", {plan.x - 1.0, 65, plan.z + 2.5});
        town.run(0.5);
    }
    Pretend& ann() { return town.server.players.at("ann"); }
    void press(int floor) {
        PlayerEvent e{Happening::clicked_block, "ann"};
        e.x = plan.x;
        e.y = plan.floors[static_cast<std::size_t>(floor)] + 2;
        e.z = plan.z + 1;
        e.text = "polished_blackstone_button[face=wall,facing=south,powered=false]";
        town.server.events.push_back(e);
        CHECK(town.run_until([&] { return ann().menu.has_value(); }, 3));
    }
    void choose(int floor) {
        town.event(Happening::picked, "ann", ann().menu->number, floor);
        ann().menu.reset();
        town.run(0.4);
    }
    int open_doors() const {
        return static_cast<int>(std::ranges::count_if(town.server.doors, [](const auto& d) { return d.second; }));
    }
};

void a_lift_takes_you_up_and_down() {
    LiftTown t;
    t.press(0);
    CHECK(t.ann().menu->choices.size() == 12);
    t.choose(9);
    CHECK(t.ann().seat != 0);
    double fastest = 0, before = t.ann().at.y;
    CHECK(t.town.run_until(
        [&] {
            fastest = std::max(fastest, std::abs(t.ann().at.y - before));
            before = t.ann().at.y;
            return t.ann().seat == 0;
        },
        20));
    CHECK(fastest < 1.6);  // smoothly
    CHECK(std::abs(t.ann().at.y - (t.plan.floors[9] + 1)) < 0.01);
    t.town.run(0.5);
    CHECK(t.open_doors() == 0);
    t.press(9);
    t.choose(0);
    CHECK(t.town.run_until([&] { return t.ann().seat == 0; }, 20) && std::abs(t.ann().at.y - 65) < 0.01);
}

void leaving_during_a_lift_ride_leaves_nothing_behind() {
    LiftTown t;
    t.press(0);
    t.choose(8);
    t.town.run(1.8);
    const std::size_t things = t.town.server.things.size();
    // Between floors nobody can step out.
    const ThingId seat = t.ann().seat;
    t.town.event(Happening::wants_out, "ann", seat);
    t.town.run(0.3);
    CHECK(t.ann().seat == seat && t.ann().refuge.y == 65);
    t.town.server.players.erase("ann");
    t.town.event(Happening::left, "ann");
    t.town.run(0.5);
    CHECK(t.open_doors() == 0 && t.town.server.things.size() < things && !t.town.server.things.contains(seat) && !t.town.life.play().is_quick());
    // The next one finds it working.
    add_player(t.town, "ann", {t.plan.x - 1.0, 65, t.plan.z + 2.5});
    t.press(0);
    t.choose(1);
    CHECK(t.town.run_until([&] { return t.ann().seat == 0; }, 20));
}

// ---- Buying and jobs, with a play of its own so that people stand where the test wants them ----

struct Stall {
    Network network{11};
    Traffic traffic{network, fleet(), 1};
    Walkways walkways{network};
    Play play{network, fleet(), 11};
    std::vector<Viewer> viewers{{"ann", {kFarX, 65, kFarZ}, 0, 0}};
    std::vector<Somebody> people{{77, "villager", "baker", {kFarX + 2, 65, kFarZ}, false, true}};
    std::vector<ParkedCar> parked;
    ThingId next = 1000;
    double now = 0;

    PlayOrders step(const PlayNews& news) {
        now += 0.1;
        const PlayScene scene{now, true, viewers, people, parked, traffic, network, walkways, [this](ThingId n) { return std::exchange(next, next + n); }, [](ThingId) {}, [](double, double) { return false; }, [](double, double) { return false; }};
        return play.step(news, scene);
    }
    static PlayNews with(PlayerEvent e) {
        PlayNews news;
        news.events.push_back(std::move(e));
        return news;
    }
    Coins coins() { return play.ledger().account("ann").balance; }
};

PlayerEvent click(ThingId thing) {
    PlayerEvent e{Happening::clicked_thing, "ann"};
    e.thing = thing;
    return e;
}
PlayerEvent pick(std::uint32_t menu, int choice, const std::string& who = "ann") {
    PlayerEvent e{Happening::picked, who};
    e.thing = menu;
    e.x = choice;
    return e;
}

void buying_costs_what_it_says_and_only_if_it_fits() {
    Stall s;
    const PlayOrders shown = s.step(Stall::with(click(77)));
    CHECK(shown.menus.size() == 1);
    const Coins before = s.coins();
    const PlayOrders order = s.step(Stall::with(pick(shown.menus[0].number, 0)));
    CHECK(order.exchanges.size() == 1 && order.exchanges[0].gives);
    const Coins price = before - s.coins();
    CHECK(price > 0);
    PlayNews full;
    full.exchanges = {false};
    s.step(full);
    CHECK(s.coins() == before);
    // The same menu cannot be used twice, nor by somebody else.
    CHECK(s.step(Stall::with(pick(shown.menus[0].number, 0))).exchanges.empty() && s.coins() == before);
    const PlayOrders second = s.step(Stall::with(click(77)));
    CHECK(s.step(Stall::with(pick(second.menus[0].number, 0, "eve"))).exchanges.empty());
    for (const int silly : {-1, 99, 1 << 30}) {
        const PlayOrders again = s.step(Stall::with(click(77)));
        CHECK(s.step(Stall::with(pick(again.menus[0].number, silly))).exchanges.empty() && s.coins() == before);
    }
    // Until there is no money left; then nothing is handed over.
    int bought = 0;
    for (int i = 0; i < 200; ++i) {
        const PlayOrders menu = s.step(Stall::with(click(77)));
        const PlayOrders got = s.step(Stall::with(pick(menu.menus[0].number, 0)));
        if (got.exchanges.empty()) {
            break;
        }
        PlayNews done;
        done.exchanges = {true};
        s.step(done);
        ++bought;
    }
    CHECK(bought == before / price && s.coins() == before - bought * price && s.coins() < price && s.play.ledger().balanced());
}

void money_comes_back_when_the_connection_breaks() {
    Stall s;
    const PlayOrders shown = s.step(Stall::with(click(77)));
    const Coins before = s.coins();
    CHECK(!s.step(Stall::with(pick(shown.menus[0].number, 0))).exchanges.empty() && s.coins() < before);
    s.play.settle_up();
    CHECK(s.coins() == before);
}

void closed_shops_and_passers_by_sell_nothing_but_talk() {
    Stall s;
    s.people[0].open = false;
    CHECK(s.step(Stall::with(click(77))).menus.empty());
    s.people[0] = {77, "mannequin", "", {kFarX + 2, 65, kFarZ}, false, true};
    std::set<std::string> lines;
    for (int i = 0; i < 40; ++i) {
        s.now += 1;
        const PlayOrders o = s.step(Stall::with(click(77)));
        CHECK(o.menus.empty() && !o.words.empty());
        lines.insert(o.words.back().text);
    }
    CHECK(lines.size() > 6);
    // From too far away nobody answers.
    s.people[0].at.x += 40;
    s.now += 1;
    CHECK(s.step(Stall::with(click(77))).words.empty());
}

void fish_and_crops_pay_once() {
    Stall s;
    const Coins before = s.coins();
    PlayerEvent fish{Happening::caught, "ann"};
    fish.text = "cod";
    s.step(Stall::with(fish));
    CHECK(s.coins() == before + 2);
    fish.text = "netherite_ingot";
    s.step(Stall::with(fish));
    CHECK(s.coins() == before + 2);
    PlayerEvent work{Happening::command, "ann"};
    work.text = "work";
    const PlayOrders jobs = s.step(Stall::with(work));
    CHECK(jobs.menus.size() == 1);
    s.step(Stall::with(pick(jobs.menus[0].number, 3)));
    PlayerEvent ear{Happening::clicked_block, "ann"};
    ear.text = "wheat[age=7]";
    for (int i = 0; i < 50; ++i) {
        s.step(Stall::with(ear));  // always the same one
    }
    CHECK(s.coins() == before + 2);
    for (int i = 0; i < 40; ++i) {
        ear.x = i;
        s.step(Stall::with(ear));
    }
    CHECK(s.coins() > before + 2 && s.coins() <= before + 2 + 10);
}

// ---- In the real city ----

void a_taxi_comes_and_takes_you_there() {
    Town town(11, {});
    town.server.land = [&town](int x, int z) { return Ground{GroundKind::ground, static_cast<float>(town.real_ground(x + 0.5, z + 0.5) + 1), 0, true, "gray_concrete"}; };
    const double y = town.real_ground(1290, 262) + 1;
    add_player(town, "ann", {1290, y, 262});
    town.run(20);
    PlayerEvent e{Happening::command, "ann"};
    e.text = "taxi";
    town.server.events.push_back(e);
    Pretend& ann = town.server.players.at("ann");
    CHECK(town.run_until([&] { return std::ranges::any_of(ann.heard, [](const std::string& s) { return s.contains("Your taxi is here"); }); }, 130));
    // Go to it and click.
    const auto taxi = std::ranges::find_if(town.life.traffic().vehicles(), [](const Vehicle& v) { return v.errand.has_value(); });
    CHECK(taxi != town.life.traffic().vehicles().end());
    const ThingId id = taxi->id;
    const auto body = [&] { return town.life.traffic().bodies(*std::ranges::find(town.life.traffic().vehicles(), id, &Vehicle::id)).vehicle; };
    Body b = body();
    ann.at = {b.middle.x + b.along_z * 2.2, b.middle.y, b.middle.z - b.along_x * 2.2};
    town.run(0.5);
    b = body();
    ThingId grip = 0;
    double nearest = 1.5;
    for (const auto& [thing, at] : town.server.things) {
        const double away = std::hypot(at.x - b.middle.x, at.z - b.middle.z);
        if (away < nearest && std::abs(at.y - b.middle.y) < 0.001 && thing > id + 8) {
            nearest = away;
            grip = thing;
        }
    }
    CHECK(grip != 0);
    town.event(Happening::clicked_thing, "ann", grip);
    town.run(0.5);
    CHECK(ann.seat != 0 && ann.menu);
    const Coins before = town.life.play().ledger().account("ann").balance;
    int choice = -1;
    for (std::size_t i = 0; i < ann.menu->choices.size(); ++i) {
        std::println("  taxi offers {} ({})", ann.menu->choices[i].name, ann.menu->choices[i].note.substr(0, ann.menu->choices[i].note.find('\n')));
        choice = choice < 0 ? static_cast<int>(i) : choice;
    }
    town.event(Happening::picked, "ann", ann.menu->number, choice);
    town.run(1);
    CHECK(town.life.play().ledger().account("ann").balance < before);
    if (ann.seat == 0) {
        CHECK(town.server.journeys.size() == 1);  // too far to drive
        return;
    }
    const Spot start = ann.at;
    CHECK(town.run_until([&] { return ann.seat == 0; }, 400));
    std::println("  the taxi drove {:.0f} blocks", std::hypot(ann.at.x - start.x, ann.at.z - start.z));
    CHECK(std::hypot(ann.at.x - start.x, ann.at.z - start.z) > 30);
}

void the_city_goes_round_a_car_that_is_driven_about() {
    Town town(11, {});
    town.server.land = [&town](int x, int z) { return Ground{GroundKind::ground, static_cast<float>(town.real_ground(x + 0.5, z + 0.5) + 1), 0, true, "gray_concrete"}; };
    const double y = town.real_ground(1290, 262) + 1;
    add_player(town, "ann", {1290, y, 262});
    town.run(15);
    // Parked cars, bicycles and the like are offered, each standing free.
    town.run(20);
    CHECK(!town.life.play().machines().empty());
    const Machine offered = town.life.play().machines().front();
    std::println("  {} things to drive are offered in the city", town.life.play().machines().size());
    Pretend& ann = town.server.players.at("ann");
    ann.at = {offered.ride.x + 1.5, offered.ride.front_y, offered.ride.z};
    town.run(0.5);
    enter(town, "ann", offered.id);
    CHECK(ann.seat != 0);
    Rng rng(3);
    int collisions = 0;
    for (int i = 0; i < 240; ++i) {
        ann.keys = std::array{"w", "wa", "wd", "w", "s"}[static_cast<std::size_t>(rng.pick(0, 4))];
        town.run(0.5);
        const Machine& m = car(town, offered.id);
        const Body mine = body_of(m.ride, fleet().kinds[static_cast<std::size_t>(m.kind)]);
        for (const Vehicle& v : town.life.traffic().vehicles()) {
            collisions += touch(town.life.traffic().bodies(v).vehicle, mine, -0.1) ? 1 : 0;
        }
    }
    std::println("  {} of 240 looks found it inside another vehicle", collisions);
    CHECK(collisions <= 2);
}

}  // namespace

int main() {
    cars_start_steer_brake_and_reverse();
    walls_stop_everything_at_any_speed();
    kerbs_and_slopes_are_taken_and_houses_are_not();
    cars_stay_out_of_the_water_and_boats_in_it();
    what_is_unknown_is_a_wall();
    others_are_not_driven_through();
    nobody_gets_out_into_a_wall();
    std::println("driving is sound");
    money_never_comes_from_nothing();
    buying_costs_what_it_says_and_only_if_it_fits();
    money_comes_back_when_the_connection_breaks();
    closed_shops_and_passers_by_sell_nothing_but_talk();
    fish_and_crops_pay_once();
    std::println("money is sound");
    a_car_can_be_driven_and_left();
    two_share_a_car_and_one_may_vanish();
    lifts_are_recognised_whichever_way_they_face();
    a_lift_takes_you_up_and_down();
    leaving_during_a_lift_ride_leaves_nothing_behind();
    std::println("seats are sound");
    the_city_goes_round_a_car_that_is_driven_about();
    a_taxi_comes_and_takes_you_there();
}
