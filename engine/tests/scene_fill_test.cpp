// From a scene to a picture: everything is where it belongs between two steps, the same things give the same picture however they were made, and a warm one
// asks the heap for nothing.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <numbers>
#include <numeric>
#include <print>

#include "engine/measure/heap_count.hpp"
#include "engine/render/order.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/scene_kinds.hpp"

using namespace scene_test;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
const Descriptions kKinds = make_kinds();

// A box of one piece, a ball of two, and whatever a test puts there.
class Library : public SceneModels {
public:
    std::map<std::string, std::vector<ModelPiece>> models{{"models/box.shape", {{.mesh = MeshId{1}, .material = MaterialId{1}}}},
                                                          {"models/ball.shape", {{.mesh = MeshId{2}, .material = MaterialId{2}}, {.mesh = MeshId{3}, .material = MaterialId{1}, .at = {{0, 1, 0}, {}}, .surrounds = true}}}};
    std::map<std::uint32_t, std::vector<Placement>> bent;  // by slot
    int asked = 0;

    std::span<const ModelPiece> pieces(const SceneModel& model) override {
        ++asked;
        const auto found = model.part.empty() ? models.find(model.path) : models.find(model.path + model.part);
        return found == models.end() ? std::span<const ModelPiece>() : found->second;
    }
    std::span<const Placement> bones(Thing thing, std::size_t, float) override {
        const auto found = bent.find(thing.slot);
        return found == bent.end() ? std::span<const Placement>() : found->second;
    }
};

bool near(Place a, Place b, double by = 1e-5) { return std::abs(a.x - b.x) < by && std::abs(a.y - b.y) < by && std::abs(a.z - b.z) < by; }
bool near(Vec3 a, Vec3 b) { return length(a - b) < 1e-4F; }

void test_places() {
    Scene scene(kKinds);
    Library library;
    Things& things = scene.things();
    Jobs jobs(1);
    Family family;
    // A car that turns a quarter round in one step, 300 km away, and a wheel two metres before it that turns about its axle meanwhile.
    const Thing car = things.make(posed({300000, 0, 0}, 0), Before{}), wheel = things.make(Pose{}, Before{}), stone = things.make(posed({5, 0, 0}, 1)), unseen = things.make(Pose{});
    CHECK(hang(things, wheel, car, {{0, 0, -2}, {}}));
    for (const Thing thing : {car, wheel, stone, unseen}) {
        scene.add(thing);
        scene.show(thing, {.path = thing == unseen ? "models/not there" : "models/box.shape"});
    }
    remember(things, jobs);
    things.set(car, posed({300010, 0, 0}, kPi / 2));
    things.get<Hangs>(wheel)->where.turn = turn_about({1, 0, 0}, 0.5F);
    family.follow(things, jobs);

    Snapshot snapshot;
    scene.fill(snapshot, 0.5F, library);
    CHECK(snapshot.size() == 3 && library.asked == 2 && snapshot.ids()[0] == InstanceId{1} && snapshot.ids()[2] == InstanceId{3} && snapshot.meshes()[0] == MeshId{1});
    const double slant = 2 * std::sqrt(0.5);
    CHECK(near(snapshot.places()[0], {300005, 0, 0}) && near(snapshot.places()[1], {300005 + slant, 0, -slant}));  // still two metres away
    CHECK(near(turned(snapshot.turns()[1], {0, 1, 0}), turned(looking(kPi / 4, 0) * turn_about({1, 0, 0}, 0.25F), {0, 1, 0})));
    CHECK(snapshot.stays()[0] == 0 && snapshot.stays()[1] == 0 && snapshot.stays()[2] != 0 && snapshot.places()[2] == (Place{5, 0, 0}));
    for (const float part : {0.0F, 1.0F}) {
        snapshot.clear();
        scene.fill(snapshot, part, library);
        for (const std::size_t i : {0U, 1U}) {
            const Thing thing = i == 0 ? car : wheel;
            const Pose& pose = part == 0 ? things.get<Before>(thing)->pose : *things.get<Pose>(thing);
            CHECK(near(snapshot.places()[i], pose.at) && std::abs(dot(snapshot.turns()[i], pose.turn)) > 0.99999F);
        }
    }
    // It comes to rest: the same number from picture to picture, and another one elsewhere.
    const auto stays = [&](float part) {
        snapshot.clear();
        scene.fill(snapshot, part, library);
        return std::vector(snapshot.stays().begin(), snapshot.stays().end());
    };
    remember(things, jobs);
    family.follow(things, jobs);
    const auto rests = stays(0.3F);
    CHECK(rests[0] != 0 && rests[1] != 0 && rests[0] != rests[1] && rests == stays(0.8F) && snapshot.places()[1] == things.get<Pose>(wheel)->at);
    things.get<Pose>(stone)->at.x += 1e-3;
    const auto moved = stays(0.8F);
    CHECK(moved[2] != 0 && moved[2] != rests[2] && moved[0] == rests[0]);
    // What bends does not stay, and its bones go along.
    library.bent[stone.slot] = {placement(Local{{1, 2, 3}, {}}), Placement{}};
    CHECK(stays(0.5F)[2] == 0 && std::ranges::equal(snapshot.bones_of(2), library.bent[stone.slot]) && snapshot.bones_of(0).empty());
    things.set(car, Hangs{wheel, {}});
    CHECK(throws<std::logic_error>([&] { scene.fill(snapshot, 1, library); }));
}

// Somebody who drives off picks up what lies there: until then it lies where it lay, and then it goes along. So does what hangs on it.
void test_hung_on_the_way(float turn) {
    Scene scene(kKinds);
    Library library;
    Things& things = scene.things();
    Jobs jobs(1);
    Family family;
    const Thing car = things.make(posed({0, 0, 0}, 0), Before{}), crate = things.make(posed({4, 0, 1}, 0.5F), Before{}), lid = things.make(Pose{}, Before{});
    CHECK(hang(things, lid, crate, {{0, 1, 0}, {}}));
    for (const Thing thing : {car, crate, lid}) {
        scene.add(thing);
        scene.show(thing, {.path = "models/box.shape"});
    }
    const auto places = [&](float part) {
        Snapshot snapshot;
        scene.fill(snapshot, part, library);
        CHECK(snapshot.size() == 3);
        return std::array{snapshot.places()[1], snapshot.places()[2]};
    };
    remember(things, jobs);
    things.set(car, posed({3, 0, 0}, turn));
    CHECK(hang_as_it_is(things, crate, car));
    family.follow(things, jobs);
    for (const float part : {0.0F, 1.0F}) {
        CHECK(near(places(part)[0], {4, 0, 1}) && near(places(part)[1], {4, 1, 1}));
    }
    // From the next step on it is as if it had always hung there.
    remember(things, jobs);
    things.set(car, posed({5, 0, 0}, turn));
    family.follow(things, jobs);
    CHECK(near(places(0)[0], {4, 0, 1}) && near(places(0.5F)[0], {5, 0, 1}) && near(places(1)[1], {6, 1, 1}));
    // The same if something lies between that has no Before, since it never moves by itself.
    things.take_away<Before>(crate);
    CHECK(near(places(0)[0], {4, 0, 1}) && near(places(0)[1], {4, 1, 1}) && near(places(0.5F)[1], {5, 1, 1}) && near(places(1)[1], {6, 1, 1}));
}

void test_sizes_and_pieces() {
    Scene scene(kKinds);
    Library library;
    library.models["models/plank"] = {{.mesh = MeshId{7}, .at = {{1, 1, 1}, {}}}, {.mesh = MeshId{8}, .at = {{1, 0, 0}, turn_about({0, 1, 0}, kPi / 2)}, .size = {1, 1, 10}}, {.mesh = MeshId{9}, .at = {{}, turn_about({0, 1, 0}, 0.5F)}}};
    library.models["models/plankend"] = {{.mesh = MeshId{5}, .no_shadow = true}};
    Things& things = scene.things();
    const Thing ball = things.make(Pose{{10, 0, 0}, {}}, Sized{{2, 2, 2}}), plank = things.make(Pose{}, Sized{{1, 2, 3}});
    CHECK(hang(things, plank, ball, {{0, 1, 0}, {}}));
    scene.add(ball), scene.add(plank);
    scene.show(ball, {.path = "models/ball.shape"}), scene.show(plank, {.path = "models/plank"});
    Snapshot snapshot;
    scene.fill(snapshot, 1, library);
    // The last piece is turned a little within what is not the same size each way: that would be skewed, so it is left out.
    CHECK(snapshot.size() == 4 && snapshot.parts()[0] == 0 && snapshot.parts()[1] == 1 && snapshot.parts()[3] == 1 && snapshot.ids()[1] == InstanceId{1} && snapshot.flags()[1].surrounds);
    CHECK(near(snapshot.places()[1], {10, 2, 0}) && near(snapshot.sizes()[1], {2, 2, 2}));
    CHECK(near(snapshot.places()[2], {12, 6, 6}) && near(snapshot.sizes()[2], {2, 4, 6}) && near(snapshot.places()[3], {12, 2, 0}));
    // Its own z lies along x: so that is as much larger as the plank is along x. Each corner is where stretching the turned piece puts it.
    CHECK(near(snapshot.sizes()[3], {6, 4, 20}));
    scene.show(plank, {.path = "models/plank", .part = "end"});
    snapshot.clear();
    scene.fill(snapshot, 1, library);
    CHECK(snapshot.size() == 3 && snapshot.meshes()[2] == MeshId{5} && snapshot.flags()[2].no_shadow);
    things.get<Sized>(ball)->by = {1, 2, 1};
    CHECK(throws<std::logic_error>([&] { scene.fill(snapshot, 1, library); }));
}

struct Drawn {
    std::uint64_t id;
    std::uint32_t part;
    Place at;
    std::uint64_t stays;
    friend bool operator==(const Drawn&, const Drawn&) = default;
};
std::vector<Drawn> drawn(Scene& scene, Library& library, const SurfaceMaterials& materials) {
    Snapshot snapshot;
    scene.fill(snapshot, 0.5F, library);
    DrawOrder drawn;
    order(snapshot, materials, drawn);
    std::vector<Drawn> out;
    for (const std::uint32_t i : drawn.instances) {
        out.push_back({static_cast<std::uint64_t>(snapshot.ids()[i]), snapshot.parts()[i], snapshot.places()[i], snapshot.stays()[i]});
    }
    return out;
}

void test_same_order() {
    SurfaceMaterials materials;
    Library library;
    for (auto& [path, pieces] : library.models) {
        for (ModelPiece& piece : pieces) {
            piece.material = materials.add({});
        }
    }
    std::vector<std::uint32_t> order(500);
    std::iota(order.begin(), order.end(), 0);
    Scene first(kKinds);
    make_families(first, order);
    const std::vector<Drawn> wanted = drawn(first, library, materials);
    CHECK(wanted.size() == 750);
    Scene loaded(kKinds);
    loaded.read(first.write());
    const std::vector<Drawn> at_rest = drawn(loaded, library, materials);  // nothing that was loaded is on its way
    CHECK(at_rest.size() == 750 && at_rest != wanted && std::ranges::all_of(at_rest, [](const Drawn& one) { return one.stays != 0; }));
    Dice dice;
    for (int round = 0; round < 10; ++round) {
        for (std::size_t i = order.size(); i > 1; --i) {
            std::swap(order[i - 1], order[dice.next(static_cast<std::uint32_t>(i))]);
        }
        Scene other(kKinds);
        const Thing gone = other.things().make(Pose{});
        make_families(other, order);
        other.things().remove(gone);
        CHECK(drawn(other, library, materials) == wanted && other.write() == first.write());
        other.read(other.write());
        CHECK(drawn(other, library, materials) == at_rest);
    }
}

void test_cost() {
    Scene scene(kKinds);
    Library library;
    library.models["models/ball.shape"].pop_back();
    std::vector<std::uint32_t> order(kWatched ? 1000 : 10000);
    std::iota(order.begin(), order.end(), 0);
    make_families(scene, order);
    Snapshot snapshot;
    std::vector<double> times;
    for (int i = 0; i < 101; ++i) {
        snapshot.clear();
        const auto start = std::chrono::steady_clock::now();
        scene.fill(snapshot, 0.5F, library);
        times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    CHECK(snapshot.size() == order.size());
    std::ranges::sort(times);
    std::println("fill() of {} things in families five deep: {:.2f} ms", order.size(), times[times.size() / 2]);
    snapshot.clear();
    heap::Meter meter;
    meter.next_frame();
    scene.fill(snapshot, 0.5F, library);
    CHECK(meter.next_frame().asked == 0);
}

}  // namespace

int main() {
    test_places();
    test_hung_on_the_way(0);  // then not one bit of its place changes when it is worked out from that of the car
    test_hung_on_the_way(kPi / 2);
    test_sizes_and_pieces();
    test_same_order();
    test_cost();
    std::println("scene_fill: all good");
}
