// Prefabs: what the text says is what is made; each can be a little different; and when the text changes, everything follows but what was changed by hand.
#include "engine/things/prefab.hpp"

#include <algorithm>
#include <cmath>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/timing.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/things/family.hpp"

using namespace engine;

namespace {

struct Glow {
    Vec3 colour{1, 1, 1};
    float reach = 5;
    bool on = true;
};
struct Weight { float kilos = 1; };
struct Aims { Thing at; };

Descriptions make_kinds() {
    Descriptions kinds;
    kinds.add_engine_kinds();
    kinds.add<Glow>("glow", field("colour", &Glow::colour).within(0, 1), field("reach", &Glow::reach).within(0, 100), field("on", &Glow::on));
    kinds.add<Weight>("weight", field("kilos", &Weight::kilos).within(0, 1e6));
    kinds.add<Aims>("aims", field("at", &Aims::at));
    return kinds;
}

constexpr std::string_view kText = R"(
# lamps
prefab lamp
  pose
  before
  glow colour=1,0.8,0.5 reach=6   # warm
  weight

prefab post from lamp
  glow reach=12
  without weight
  part bulb is lamp               # stands before the arm on which it hangs
    hangs on=@arm at=0.5,0,0
    glow reach=3
  part arm
    pose
    hangs on=@root at=0,3,0 turn=90
    aims at=@bulb

prefab pair
  pose
  part left is post
    hangs on=@root at=-2,0,0
  part right is post
    hangs on=@root at=2,0,0
)";

bool near(Place a, Place b) { return length(a - b) < 1e-5F; }

void test_make() {
    const Descriptions kinds = make_kinds();
    const Prefabs prefabs(kinds, kText);
    CHECK(prefabs.names() == (std::vector<std::string_view>{"lamp", "post", "pair"}) && prefabs.has("post") && !prefabs.has("arm"));
    Things things;
    const Thing lamp = prefabs.make(things, "lamp", {.at = {1, 2, 3}, .turn = {}});
    CHECK(things.size() == 1 && things.get<Glow>(lamp)->reach == 6 && things.get<Glow>(lamp)->colour.y == 0.8F && things.get<Glow>(lamp)->on && things.get<Weight>(lamp)->kilos == 1);
    CHECK(things.get<Pose>(lamp)->at == (Place{1, 2, 3}) && things.get<Before>(lamp)->pose.at == things.get<Pose>(lamp)->at);

    // Turned to the east: what is to its right is in the south then.
    std::vector<Thing> made_now;
    const Thing post = prefabs.make(things, "post", posed({10, 0, 0}, 1.5707963F), {}, &made_now);
    const std::vector<Thing> parts = prefabs.parts(things, post);
    CHECK(made_now == parts);
    CHECK(parts.size() == 3 && parts[0] == post && things.get<Glow>(post)->reach == 12 && things.get<Glow>(post)->colour.y == 0.8F && things.get<Weight>(post) == nullptr);
    CHECK(things.get<Glow>(parts[1])->reach == 3 && things.get<Weight>(parts[1]) != nullptr && things.get<Hangs>(parts[1])->on == parts[2] && things.get<Hangs>(parts[2])->on == post && things.get<Aims>(parts[2])->at == parts[1]);
    CHECK(near(things.get<Pose>(parts[2])->at, {10, 3, 0}) && near(things.get<Pose>(parts[1])->at, {9.5, 3, 0}));  // two quarter turns: to the west
    CHECK(near(things.get<Before>(parts[1])->pose.at, {9.5, 3, 0}));

    const Thing pair = prefabs.make(things, "pair");
    const std::vector<Thing> all = prefabs.parts(things, pair);
    CHECK(all.size() == 7 && things.get<Hangs>(all[2])->on == all[3] && things.get<Aims>(all[6])->at == all[5] && near(things.get<Pose>(all[3])->at, {-2, 3, 0}));
    const std::vector<Pose> made = [&] {
        std::vector<Pose> out;
        std::ranges::transform(all, std::back_inserter(out), [&](Thing t) { return *things.get<Pose>(t); });
        return out;
    }();
    Jobs jobs(2);
    Family family;
    family.follow(things, jobs);  // finds them where they are already
    for (std::size_t i = 0; i < all.size(); ++i) {
        CHECK(near(things.get<Pose>(all[i])->at, made[i].at));
    }
}

void test_own() {
    const Descriptions kinds = make_kinds();
    const Prefabs prefabs(kinds, kText);
    Things things;
    const Thing plain = prefabs.make(things, "post", {.at = {5, 0, 0}, .turn = {}});
    CHECK(prefabs.changes(things, plain).empty());
    const std::string_view changes = "glow reach=20 on=off\nweight kilos=3\npart bulb\nglow colour=0,1,0\nwithout weight\n";
    const Thing own = prefabs.make(things, "post", {}, changes);
    CHECK(things.get<Glow>(own)->reach == 20 && things.get<Glow>(own)->colour.y == 0.8F && things.get<Glow>(prefabs.parts(things, own)[1])->colour.y == 1);
    CHECK(prefabs.changes(things, own) == changes);  // the same text again
    CHECK(prefabs.changes(things, prefabs.make(things, "post", {}, "glow reach=20; part arm; drives value=1;2;3;4")) == "glow reach=20\npart arm\ndrives value=1;2;3;4\n");
    // It does not matter how it came about.
    things.get<Glow>(plain)->reach = 7, things.get<Pose>(plain)->at.x = 9;
    CHECK(prefabs.changes(things, plain) == "glow reach=7\n");
    CHECK(prefabs.changes(things, things.make(Glow{})).empty());

    const std::size_t before = things.size();
    for (const std::string_view wrong : {"glow reach=101", "glow reach", "glow far=1", "light reach=1", "part leg", "without drives", "prefab x", "part leg is lamp", "part bulb is lamp", "hangs on=@leg", "without glow; part bulb; without glow; without pose; without before; without weight; without hangs"}) {
        CHECK(throws<std::invalid_argument>([&] { prefabs.make(things, "post", {}, wrong); }));
    }
    CHECK(throws<std::invalid_argument>([&] { prefabs.make(things, "tree"); }) && things.size() == before);
}

void test_sizes() {
    const Descriptions kinds = make_kinds();
    const std::string tree = "prefab tree\n pose\n size by=2,2,2\n part branch\n  pose\n  hangs on=@root at=0,3,0\n part leaf\n  pose\n  size by=1,0.1,1\n  hangs on=@branch at=1,0,0\n";
    const Prefabs prefabs(kinds, tree);
    Things things;
    const std::vector<Thing> parts = prefabs.parts(things, prefabs.make(things, "tree"));
    CHECK(near(things.get<Pose>(parts[1])->at, {0, 6, 0}) && near(things.get<Pose>(parts[2])->at, {2, 6, 0}));
    // What could not be made is no prefab, and no change.
    for (const std::string_view wrong : {"size by=1,2,1", "part branch\nsize by=1,2,1", "part branch\nhangs on=@leaf", "part branch\nhangs on=@branch", "size by=0,0,0", "size by=-1,-1,-1"}) {
        CHECK(throws<std::invalid_argument>([&] { prefabs.make(things, "tree", {}, wrong); }));
        CHECK(throws<std::invalid_argument>([&] { Prefabs(kinds, tree + "prefab other from tree\n" + std::string(wrong)); }));
    }
    CHECK(things.size() == 3);
}

// The text says which line is wrong, whatever is wrong with it.
void test_mistakes() {
    const Descriptions kinds = make_kinds();
    const auto complains = [&](std::string_view text, std::string_view line, std::string_view about) {
        try {
            const Prefabs prefabs(kinds, text);
        } catch (const std::invalid_argument& error) {
            const std::string said = error.what();
            if (said.starts_with(std::string(line) + ":") && said.contains(about)) {
                return true;
            }
            std::println("said: {}", said);
        }
        return false;
    };
    CHECK(complains("\nglow", "line 2", "belongs to no prefab") && complains("prefab", "line 1", "prefab NAME") && complains("prefab A\npose", "line 1", "prefab NAME") && complains("prefab a b", "line 1", "prefab NAME"));
    CHECK(complains("prefab a from b\npose", "line 1", "no prefab b") && complains("prefab a\npose\nprefab a\npose", "line 3", "two prefabs") && complains("prefab a\n\nprefab b\npose", "line 1", "no data"));
    CHECK(complains("prefab a\npose\nglow reach=x", "line 3", "a number") && complains("prefab a\npose\nglow reach = 3", "line 3", "FIELD=VALUE") && complains("prefab a\npose\nflow", "line 3", "called \"flow\""));
    CHECK(complains("prefab a\npose\nhangs on=@b", "line 1", "@b") && complains("prefab a\npose\npart b is a", "line 3", "above this one") && complains("prefab a\npose\nwithout glow", "line 3", "without"));
    CHECK(Prefabs(kinds, "").names().empty() && Prefabs(kinds, "# nothing\n\n").names().empty());

    // Rubbish never does anything but throw.
    Dice dice;
    int refused = 0;
    const int times = kWatched ? 2000 : 20'000;
    for (int i = 0; i < times; ++i) {
        std::string text(kText);
        for (std::uint32_t change = 0; change <= dice.next(4); ++change) {
            const std::size_t at = dice.next(static_cast<std::uint32_t>(text.size()) - 1);
            dice.next(2) == 0 ? text.erase(at, dice.next(9)) : text.insert(at, 1, " \n=@,;#/a0"[dice.next(9)]);
        }
        try {
            const Prefabs prefabs(kinds, text);
            Things things;
            for (const std::string_view name : prefabs.names()) {
                const Thing root = prefabs.make(things, name);
                CHECK(prefabs.changes(things, root).empty());
            }
        } catch (const std::invalid_argument&) {
            ++refused;
        }
    }
    std::println("{} of {} damaged texts were refused, and the others made what they said", refused, times);
    CHECK(refused > times / 10 && refused < times);
}

void test_renew() {
    const Descriptions kinds = make_kinds();
    const Prefabs old(kinds, kText);
    Things things;
    const Thing plain = old.make(things, "post"), own = old.make(things, "post", {}, "glow reach=20"), lamp = old.make(things, "lamp", {.at = {7, 0, 0}, .turn = {}}), pair = old.make(things, "pair");
    const Thing stranger = things.make(Glow{});
    const Prefabs now(kinds, R"(
prefab post                       # other numbers than before, and no lamp any more
  pose
  before
  glow colour=0.2,0.2,1 reach=30
  drives value=1;0;0;0
  part arm
    pose
    hangs on=@root at=0,4,0
prefab pair
  pose
)");
    now.renew(things, old);
    CHECK(things.get<Glow>(plain)->reach == 30 && things.get<Glow>(plain)->colour.z == 1);
    CHECK(things.get<Glow>(own)->reach == 20 && things.get<Glow>(own)->colour.z == 1);  // its own stays, the rest follows
    CHECK(things.get<Drives>(plain)->value[0] == 1 && now.changes(things, plain).empty() && now.changes(things, own) == "glow reach=20\n");
    const std::vector<Thing> parts = now.parts(things, plain);
    CHECK(parts.size() == 2 && things.get<Hangs>(parts[1])->where.at.y == 4 && things.get<Hangs>(parts[1])->on == plain && things.get<Aims>(parts[1]) == nullptr);
    CHECK(things.get<Glow>(lamp)->reach == 6 && things.get<MadeFrom>(lamp) == nullptr && things.get<Pose>(lamp)->at.x == 7);
    CHECK(now.parts(things, pair).size() == 1 && things.get<Glow>(stranger)->reach == 5);
}

void test_cost() {
    const Descriptions kinds = make_kinds();
    const Prefabs prefabs(kinds, kText);
    constexpr int kMany = 20'000;
    const auto time = [&](auto&& make_one) {
        Things things;
        Stopwatch watch;
        for (int i = 0; i < kMany; ++i) {
            make_one(things, Pose{{static_cast<double>(i), 0, 0}, {}});
        }
        return watch.seconds() * 1e6 / kMany;
    };
    const double by_hand = time([](Things& things, const Pose& at) { things.make(at, Before{at, {}}, Glow{{1, 0.8F, 0.5F}, 6, true}, Weight{1}); });
    const double one = time([&](Things& things, const Pose& at) { prefabs.make(things, "lamp", at); }), changed = time([&](Things& things, const Pose& at) { prefabs.make(things, "lamp", at, "glow reach=9"); });
    std::println("a lamp takes {:.2f} us by hand, {:.2f} us from its prefab, {:.2f} us with a change", by_hand, one, changed);
}

}  // namespace

int main() {
    test_make();
    test_own();
    test_sizes();
    test_mistakes();
    test_renew();
    test_cost();
}
