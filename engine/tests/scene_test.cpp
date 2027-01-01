// Scenes in files: saved, loaded and saved again they are the same to the byte, whatever is in them; and no file, however wrong, ends the program or changes the
// scene that is there.
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <limits>
#include <numeric>
#include <print>
#include <sstream>
#include <thread>

#include "engine/base/sealed_file.hpp"
#include "engine/base/timing.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/scene_kinds.hpp"

using namespace scene_test;
namespace fs = std::filesystem;

namespace {

const Descriptions kKinds = make_kinds();
const Prefabs kMade(kKinds, kPrefabs);

std::string why(Scene& scene, std::string_view text) {
    try {
        scene.read(text, "a.scene");
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "";
}
std::string why_not_saved(const Scene& scene) {
    try {
        static_cast<void>(scene.write());
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "";
}
// Loads it into another scene, and expects the same bytes from there.
std::string again(const Scene& scene) {
    const std::string text = scene.write();
    Scene other(kKinds, &kMade);
    other.read(text);
    CHECK(other.write() == text);
    return text;
}

// One of everything.
void fill_with_all(Scene& scene) {
    Things& things = scene.things();
    const Thing car = things.make(posed({1e7 + 0.125, -2, 3}, 0.7F, 0.3F), Before{}, Sized{{2, 2, 2}});
    const Thing wheel = things.make(Pose{}, Sized{{1, 3, 0.5F}}, Drives{{1, 2, 3, 4}}), loose = things.make(Marked{});
    CHECK(hang(things, wheel, car, {{1, 0.5F, 0}, looking(0.3F, 0)}));
    for (const Thing thing : {car, wheel, loose}) {
        scene.add(thing);
    }
    scene.call(car, "Großvaters Käfer \"Юрий\" 車 🚗 \\ # no comment\n\t\x01 end");
    scene.show(car, {.path = "Autos/Käfer 1.glb"});
    scene.show(wheel, {.path = "Autos/Käfer 1.glb", .part = "vorn links = \"1\""});
    using I = std::numeric_limits<std::int64_t>;
    using U = std::numeric_limits<std::uint64_t>;
    using D = std::numeric_limits<double>;
    using F = std::numeric_limits<float>;
    scene.add(things.make(Numbers{I::min(), U::max(), D::max(), F::denorm_min(), -128, Mood::cross}, Pose{{D::lowest(), D::denorm_min(), -0.0}, {}}));
    scene.add(things.make(Numbers{I::max(), 0, D::min(), F::lowest(), 127, Mood::calm}));
    scene.add(things.make(Friends{car, {wheel, {}, loose}}));
    scene.make("post", posed({5, 0, 5}, 1));
    const Thing own = scene.make("post", posed({9, 0, 5}, 1), "glow reach=20\nmarked\npart bulb\nglow on=off\npart arm\nhangs at=0,4,0");
    const std::vector<Thing> parts = kMade.parts(things, own);
    CHECK(parts.size() == 3);
    things.get<Friends>(parts[2])->others[1] = loose;
    things.take_away<Glow>(parts[1]);
}

void test_same_bytes() {
    Scene scene(kKinds, &kMade);
    CHECK(again(scene) == "scene 1 last=0\nend\n");
    fill_with_all(scene);
    const std::string text = again(scene);
    CHECK(text.contains("thing 9 prefab=post:arm root=@7\n  friends others") == false && text.contains("thing 7 prefab=post\n  pose at=5,0,5"));

    // What was loaded is what was there.
    const std::vector<Thing> was = scene.all();
    Scene other(kKinds, &kMade);
    other.read(text);
    const std::vector<Thing> is = other.all();
    CHECK(is.size() == 12 && other.things().size() == 12 && was.size() == 12);
    Things &a = scene.things(), &b = other.things();
    for (std::size_t i = 0; i < is.size(); ++i) {
        CHECK(other.id_of(is[i]) == scene.id_of(was[i]) && other.name_of(is[i]) == scene.name_of(was[i]) && other.model_of(is[i]) == scene.model_of(was[i]) && a.kinds_any(was[i]) == b.kinds_any(is[i]));
        if (const Pose* const pose = b.get<Pose>(is[i])) {
            CHECK(pose->at == a.get<Pose>(was[i])->at && pose->turn == a.get<Pose>(was[i])->turn);
            CHECK(b.get<Before>(is[i]) == nullptr || b.get<Before>(is[i])->pose.at == pose->at);
        }
    }
    const Friends& friends = *b.get<Friends>(is[5]);
    CHECK(friends.best == is[0] && friends.others[0] == is[1] && friends.others[1] == Thing{} && friends.others[2] == is[2]);
    CHECK(b.get<Hangs>(is[1])->on == is[0] && b.get<Glow>(is[9])->reach == 20 && b.get<Glow>(is[9])->colour.x == 1 && b.get<Glow>(is[10]) == nullptr && b.get<Friends>(is[11])->best == is[10]);
    CHECK(kMade.parts(b, is[9]).size() == 3 && kMade.changes(b, is[9]) == kMade.changes(a, was[9]) && other.find("Großvaters Käfer") == Thing{} && other.find(scene.name_of(was[0])) == is[0]);

    // In another order, with Windows' ends of lines and with remarks it is the same scene.
    std::string changed = "# a remark\n\n";
    for (const char c : text) {
        changed += c == '\n' ? std::string("   # \"remark\r\n") : std::string(1, c);
    }
    other.read(changed);
    CHECK(other.write() == text);
    other.read("scene 1 last=40\nthing 9 name=\"\"\npose\nhangs on=@3\nthing 3\npose at=1,1,1\nend");
    CHECK(other.write() == "scene 1 last=40\nthing 3\n  pose at=1,1,1\nthing 9\n  pose\n  hangs on=@3\nend\n" && other.things().get<Pose>(other.find(SceneId{9}))->at.x == 1);
}

// Ids are never given twice, and old handles mean nothing in what was loaded.
void test_ids() {
    Scene scene(kKinds);
    Things& things = scene.things();
    const Thing a = things.make(Marked{}), b = things.make(Marked{}), c = things.make(Marked{});
    CHECK(scene.add(a) == SceneId{1} && scene.add(b) == SceneId{2} && scene.add(a) == SceneId{1} && scene.id_of(c) == SceneId{} && scene.find(SceneId{2}) == b && scene.find(SceneId{7}) == Thing{});
    CHECK(throws<std::invalid_argument>([&] { scene.add(c, SceneId{2}); }) && throws<std::invalid_argument>([&] { scene.add(a, SceneId{5}); }) && throws<std::invalid_argument>([&] { scene.add(c, SceneId{}); }));
    CHECK(throws<std::invalid_argument>([&] { scene.call(c, "c"); }) && throws<std::invalid_argument>([&] { scene.call(a, "\xff"); }) && throws<std::invalid_argument>([&] { scene.show(a, {"", "part"}); }));
    things.remove(b);
    CHECK(scene.find(SceneId{2}) == Thing{} && scene.id_of(b) == SceneId{} && scene.all().size() == 1 && throws<std::invalid_argument>([&] { scene.add(b); }));
    const Thing d = things.make(Marked{});  // in the slot of b
    CHECK(d.slot == b.slot && scene.id_of(d) == SceneId{} && scene.add(d) == SceneId{3});
    scene.leave(d);
    CHECK(scene.id_of(d) == SceneId{} && things.alive(d) && scene.write() == "scene 1 last=3\nthing 1\n  marked\nend\n");
    scene.read(scene.write());
    CHECK(&scene.things() != &things && !scene.things().alive(a) && !scene.things().alive(d) && scene.things().size() == 1);
    CHECK(scene.add(scene.things().make(Marked{})) == SceneId{4});
    scene.add(scene.things().make(Marked{}), SceneId{0xffffffffffffffff});
    CHECK(again(scene).contains("thing 18446744073709551615\n") && throws<std::length_error>([&] { scene.add(scene.things().make(Marked{})); }));

    // Many that come and go.
    Scene busy(kKinds);
    Dice dice;
    std::vector<std::pair<Thing, SceneId>> there;
    for (int i = 0; i < 5000; ++i) {
        if (there.empty() || dice.next(5) > 1) {
            const Thing thing = busy.things().make(Marked{});
            there.emplace_back(thing, busy.add(thing));
        } else {
            const std::size_t which = dice.next(static_cast<std::uint32_t>(there.size()));
            dice.next(2) == 0 ? static_cast<void>(busy.things().remove(there[which].first)) : busy.leave(there[which].first);
            there.erase(there.begin() + static_cast<std::ptrdiff_t>(which));
        }
    }
    const std::vector<Thing> all = busy.all();
    CHECK(all.size() == there.size() && std::ranges::equal(all, there, {}, {}, &std::pair<Thing, SceneId>::first));
    for (const auto& [thing, id] : there) {
        CHECK(busy.id_of(thing) == id && busy.find(id) == thing);
    }
}

// What is different from the prefab is saved, and when the prefab changes the rest follows.
void test_prefabs() {
    Scene scene(kKinds, &kMade);
    const Thing post = scene.make("post", {}, "glow reach=20");
    CHECK(scene.write() == "scene 1 last=3\nthing 1 prefab=post\n  glow reach=20\nthing 2 prefab=post:bulb root=@1\nthing 3 prefab=post:arm root=@1\nend\n");
    const std::string saved = scene.write();
    std::string text(kPrefabs);
    text.replace(text.find("reach=6"), 7, "reach=8 on=off");
    const Prefabs newer(kKinds, text);
    Scene later(kKinds, &newer);
    later.read(saved);
    CHECK(later.things().get<Glow>(later.find(SceneId{1}))->reach == 20 && !later.things().get<Glow>(later.find(SceneId{1}))->on && later.things().get<Glow>(later.find(SceneId{2}))->reach == 8);
    scene.renew(newer);
    CHECK(scene.write() == saved && scene.things().get<Glow>(scene.find(SceneId{2}))->reach == 8);

    // The arm goes: the bulb hangs on nobody, and that is how it comes back. Then the root: its parts are parts of nobody.
    Things& things = scene.things();
    things.remove(scene.find(SceneId{3}));
    CHECK(again(scene).contains("thing 2 prefab=post:bulb root=@1\n  pose at=") && again(scene).contains("  without hangs\n"));
    things.remove(post);
    CHECK(again(scene).contains("thing 2 prefab=post:bulb root=none\n"));

    Scene bare(kKinds);
    CHECK(why(bare, saved).starts_with("a.scene, line 2: ") && throws<std::invalid_argument>([&] { bare.make("post"); }));
    const Descriptions others = make_kinds();
    CHECK(throws<std::logic_error>([&] { Scene(others, &kMade); }));
}

void test_deep() {
    constexpr int kDeep = kWatched ? 2000 : 20000;
    Scene scene(kKinds);
    Things& things = scene.things();
    Thing up = things.make(Pose{}, Sized{{2, 2, 2}});
    scene.add(up, SceneId{kDeep});
    for (int i = kDeep - 1; i > 0; --i) {  // those above have the higher ids
        const Thing next = things.make(Pose{}, Hangs{up, {{0, 0.5F, 0}, {}}});
        scene.add(next, SceneId{static_cast<std::uint64_t>(i)});
        up = next;
    }
    Scene other(kKinds);
    other.read(scene.write());
    CHECK(other.write() == scene.write() && other.things().get<Pose>(other.find(SceneId{1}))->at.y == kDeep - 1);
}

// What could not be loaded again is not saved, and the message says who it is.
void test_not_saved() {
    const auto refused = [](auto spoil) {
        Scene scene(kKinds, &kMade);
        Things& things = scene.things();
        const Thing first = things.make(Pose{}), second = things.make(Pose{});
        scene.add(first), scene.add(second);
        scene.call(second, "zwei");
        CHECK(hang(things, second, first, {}));
        spoil(things, first, second);
        return why_not_saved(scene);
    };
    constexpr float kNone = std::numeric_limits<float>::quiet_NaN();
    CHECK(refused([](auto&&...) {}).empty());
    CHECK(refused([](Things& things, Thing first, Thing) { things.get<Pose>(first)->at.y = static_cast<double>(kNone); }).starts_with("the scene cannot be saved: thing 1: pose at"));
    CHECK(refused([](Things& things, Thing, Thing second) { things.set(second, Glow{.reach = 101}); }).starts_with("the scene cannot be saved: thing 2 (\"zwei\"): glow reach has to be from 0 to 100"));
    CHECK(refused([](Things& things, Thing first, Thing) { things.set(first, Sized{{1, 2, 1}}); }).contains("skewed"));
    CHECK(refused([](Things& things, Thing first, Thing) { things.set(first, Sized{{0, 0, 0}}); }).contains("is 0 times as large"));
    CHECK(refused([](Things& things, Thing first, Thing second) { things.set(first, Hangs{second, {}}); }).contains("hangs on itself"));
    CHECK(refused([](Things& things, Thing first, Thing) { things.set(first, Friends{things.make(Pose{}), {}}); }).contains("friends best is a thing that is not in the scene"));
    CHECK(refused([](Things& things, Thing first, Thing second) { things.set(first, Sized{{300, 300, 300}}), things.set(second, Sized{{300, 1, 1}}); }).contains("90000 times as large"));
    CHECK(refused([](Things& things, Thing first, Thing) { things.set(first, Numbers{.mood = Mood{7}}); }).contains("numbers mood"));
    // Gone is none. And a turn whose length has drifted is made even, and stays so from then on.
    CHECK(refused([](Things& things, Thing first, Thing) { const Thing gone = things.make(Pose{}); things.set(first, Friends{gone, {}}), things.remove(gone); }).empty());
    Scene scene(kKinds);
    scene.add(scene.things().make(Pose{{}, {0, 0.6F, 0, 0.8001F}}));
    scene.add(scene.things().make(Pose{{}, {0, 0, 0, 1.0001F}}));
    CHECK(again(scene).contains("thing 2\n  pose\n"));
}

void test_wrong() {
    Scene scene(kKinds, &kMade);
    fill_with_all(scene);
    const std::string before = scene.write();
    const Things* const store = &scene.things();
    const auto wrong = [&](std::string_view text, int line, std::string_view reason) {
        const std::string message = why(scene, text), start = "a.scene, line " + std::to_string(line) + ": ";
        if (!message.starts_with(start) || !message.contains(reason)) {
            std::println(stderr, "for\n{}\nthe message is: {}", text, message);
        }
        CHECK(message.starts_with(start) && message.contains(reason) && &scene.things() == store && scene.write() == before);
    };
    wrong("", 1, "empty");
    wrong("\n\n", 2, "empty");
    wrong("thing 1\npose\nend", 1, "no scene");
    wrong("scene\nend", 1, "no scene");
    wrong("scene 0\nend", 1, "no scene");
    wrong("scene 1 first=3\nend", 1, "last=");
    wrong("scene 2 what=ever\nnobody knows", 1, "newer version");
    CHECK(throws<NewerVersion>([&] { scene.read("scene 2"); }));
    const auto body = [&](std::string_view text, int line, std::string_view reason) { wrong("scene 1\n" + std::string(text) + "\nend\n", line + 1, reason); };
    wrong("scene 1\nthing 1\n  pose\n", 3, "cut off");
    body("end", 2, "after the end");
    body("end now", 1, "alone");
    body("pose", 1, "belongs to no thing");
    for (const std::string_view id : {"", "x", "0", "-1", "18446744073709551616", "1.5", "1x"}) {
        body("thing " + std::string(id), 1, "its id");
    }
    body("thing 1\npose\nthing 2\npose\nthing 1\npose", 5, "two things with the id 1; the other one is in line 2");
    body("thing 1", 1, "no data at all");
    body("thing 1\npose\nwithout pose", 1, "no data at all");
    body("thing 1\npose\nwithout glow", 3, "without");
    body("thing 1\nposes", 2, "no kind of data called \"poses\"");
    body("thing 1\npose up=1", 2, "no field up");
    body("thing 1\npose at", 2, "no value");
    body("thing 1\npose at=1,2", 2, "three numbers");
    body("thing 1\npose at=1,2,1e999", 2, "three numbers");
    body("thing 1\npose at=1,2,nan", 2, "three numbers");
    body("thing 1\npose turn=0,0,0,0", 2, "a turn");
    body("thing 1\nnumbers small=128", 2, "8 bits");
    body("thing 1\nnumbers natural=18446744073709551616", 2, "64 bits");
    body("thing 1\nnumbers natural=-1", 2, "64 bits");
    body("thing 1\nnumbers mood=merry", 2, "words");
    body("thing 1\nglow reach=101", 2, "from 0 to 100");
    body("thing 1\nbefore at=1,2,3", 2, "follows");
    body("thing 1 name=Anna\npose", 1, "quotes");
    body("thing 1 name=\"Anna\npose", 1, "quotes");
    body("thing 1 name=\"Anna\\\"\npose", 1, "quotes");
    body("thing 1 name=\"A\"nna\"\"\npose", 1, "quotes");
    body("thing 1 name=\"\\q\"\npose", 1, "quotes");
    for (const std::string_view bytes : {"\xff", "\x80", "\xc3", "\xc0\x80", "\xe0\x80\x80", "\xed\xa0\x80", "\xf0\x80\x80\x80", "\xf4\x90\x80\x80", "\\xff"}) {
        body("thing 1 name=\"" + std::string(bytes) + "\"\npose", 1, "UTF-8");
    }
    body("thing 1 name=\"a\" name=\"b\"\npose", 1, "twice");
    body("thing 1 colour=3\npose", 1, "is not one of");
    body("thing 1 part=\"door\"\npose", 1, "no model");
    body("thing 1 prefab=tree", 1, "no prefab tree");
    body("thing 1 prefab=post:leg root=none", 1, "no such part");
    body("thing 1 prefab=post:arm", 1, "needs root=");
    body("thing 1 prefab=post root=@1", 1, "only a part");
    body("thing 1 prefab=post:arm root=7", 1, "@ and an id");
    body("thing 1 prefab=post:arm root=@7\nwithout hangs", 1, "its root @7");
    body("thing 7\npose\nthing 1 prefab=post:arm root=@7\nwithout hangs", 3, "its root @7");
    body("thing 1 prefab=post:arm root=none", 1, "on nobody");
    body("thing 1\nfriends best=@2", 2, "names @2");
    body("thing 1\nfriends best=2", 2, "@ and the id");
    body("thing 1\nfriends others=@1;none", 2, "names 2 things");
    body("thing 1\nfriends best=@1;@1", 2, "names 2 things");
    body("thing 1\npose\nhangs on=@2", 3, "names @2");
    body("thing 1\npose\nhangs at=1,2,3", 3, "on nobody");
    body("thing 1\npose\nhangs on=@2\nthing 2\nmarked", 3, "no pose");
    body("thing 1\npose at=1,2,3\nhangs on=@2\nthing 2\npose", 2, "follows from that");
    body("thing 1\npose\nhangs on=@1", 3, "on itself");
    body("thing 1\npose\nhangs on=@2\nthing 2\npose\nhangs on=@3\nthing 3\npose\nhangs on=@1", 3, "on itself");
    body("thing 4\npose\nhangs on=@2\nthing 2\npose\nhangs on=@3\nthing 3\npose\nhangs on=@2", 6, "on itself");
    body("thing 1\npose\nhangs on=@2\nthing 2\npose\nsize by=1,1,2", 3, "skewed");
    body("thing 1\nsize by=0,0,0", 2, "size by");
    body("thing 1\npose\nsize by=300,1,1\nhangs on=@2\nthing 2\npose\nsize by=300,300,300", 4, "times as large");
}

// Cut off at each byte, and damaged in every way that chance knows. Each time there is a reason, or a scene that can be saved and loaded again.
void test_damaged() {
    Scene scene(kKinds, &kMade), other(kKinds, &kMade);
    fill_with_all(scene);
    const std::string before = scene.write();
    const Things* store = &scene.things();
    for (std::size_t length = 0; length + 1 < before.size(); ++length) {
        CHECK(why(scene, std::string_view(before).substr(0, length)).starts_with("a.scene, line ") && &scene.things() == store);
    }
    CHECK(scene.write() == before);
    CHECK(why(other, std::string_view(before).substr(0, before.size() - 1)).empty() && other.write() == before);  // only the end of the last line is missing

    Dice dice;
    constexpr std::string_view kSigns = "\n \"\\@=;,#-.0123456789ex\xff";
    int refused = 0;
    constexpr int kTimes = kWatched ? 3000 : 30000;
    for (int i = 0; i < kTimes; ++i) {
        std::string text = before;
        for (std::uint32_t change = dice.next(3) + 1; change > 0; --change) {
            const std::size_t at = dice.next(static_cast<std::uint32_t>(text.size())), other_at = dice.next(static_cast<std::uint32_t>(text.size()));
            switch (dice.next(5)) {
                case 0: text[at] = static_cast<char>(dice.next(256)); break;
                case 1: text[at] = kSigns[dice.next(static_cast<std::uint32_t>(kSigns.size()))]; break;
                case 2: text.erase(at, dice.next(20)); break;
                case 3: text.insert(at, text.substr(other_at, dice.next(40))); break;
                default: text.insert(at, 1, kSigns[dice.next(static_cast<std::uint32_t>(kSigns.size()))]); break;
            }
        }
        const std::string message = why(scene, text);
        if (!message.empty()) {
            CHECK(message.starts_with("a.scene, line ") && &scene.things() == store && (i % 50 != 0 || scene.write() == before));
            ++refused;
            continue;
        }
        const std::string now = scene.write();
        CHECK(why(other, now).empty() && other.write() == now);
        CHECK(why(scene, before).empty() && scene.write() == before);
        store = &scene.things();
    }
    std::println("{} of {} damaged files were refused, and the others made what they said", refused, kTimes);
    CHECK(refused > kTimes / 2 && refused < kTimes);
}

std::string bytes_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

void test_files() {
    const fs::path folder = fs::temp_directory_path() / ("scene_test_" + std::to_string(::getpid()) + " Straße");
    fs::create_directories(folder / "a folder");
    const fs::path file = folder / "Platz.scene";
    Scene scene(kKinds, &kMade), other(kKinds, &kMade);
    fill_with_all(scene);
    scene.save(file);
    other.load(file);
    other.save(file);
    CHECK(bytes_of(file) == scene.write() && std::distance(fs::directory_iterator(folder), {}) == 2);

    const auto message = [&](auto action) {
        try {
            action();
        } catch (const std::runtime_error& error) {
            return std::string(error.what());
        }
        return std::string();
    };
    const std::string before = other.write();
    std::ofstream(folder / "wrong.scene") << "scene 1\nthing 1\n  pose at=1\nend\n";
    CHECK(message([&] { other.load(folder / "wrong.scene"); }).starts_with((folder / "wrong.scene").string() + ", line 3: pose at"));
    CHECK(message([&] { other.load(folder / "none.scene"); }).contains("none.scene") && message([&] { other.load(folder / "a folder"); }).contains("a folder") && other.write() == before);
    CHECK(message([&] { scene.save(folder / "a folder"); }).contains("a folder") && !fs::exists(folder / "a folder.part"));
    CHECK(message([&] { scene.save(folder / "not there" / "x.scene"); }).contains("x.scene"));
    // What cannot be saved leaves the old file alone.
    scene.things().get<Pose>(scene.find(SceneId{1}))->at.x = std::numeric_limits<double>::infinity();
    CHECK(!message([&] { scene.save(file); }).empty() && bytes_of(file) == before && !fs::exists(file.string() + ".part"));

    // Ended by force while it saves, again and again: the file is always whole. (Of a power cut no test here can say anything.)
    Scene one(kKinds), two(kKinds);
    std::vector<std::uint32_t> order(300);
    std::iota(order.begin(), order.end(), 0);
    make_families(one, order);
    make_families(two, {order.begin(), order.begin() + 200});
    const std::string first = one.write(), second = two.write();
    one.save(file);
    Dice dice;
    for (int i = 0; i < (kWatched ? 20 : 200); ++i) {
        const pid_t child = ::fork();
        CHECK(child >= 0);
        if (child == 0) {
            for (;;) {
                two.save(file);
                one.save(file);
            }
        }
        std::this_thread::sleep_for(std::chrono::microseconds(dice.next(3000)));
        CHECK(::kill(child, SIGKILL) == 0 && ::waitpid(child, nullptr, 0) == child);
        const std::string found = bytes_of(file);
        CHECK(found == first || found == second);
    }
    fs::remove_all(folder);
}

void test_cost() {
    Scene scene(kKinds), other(kKinds);
    std::vector<std::uint32_t> order(kWatched ? 1000 : 10000);
    std::iota(order.begin(), order.end(), 0);
    make_families(scene, order);
    constexpr int kTimes = 9;
    const fs::path file = fs::temp_directory_path() / ("scene_cost_" + std::to_string(::getpid()));
    std::vector<double> writing, saving, loading;
    const auto timed = [](std::vector<double>& into, auto work) {
        const auto start = std::chrono::steady_clock::now();
        work();
        into.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    };
    for (int i = 0; i < kTimes; ++i) {
        timed(writing, [&] { CHECK(!scene.write().empty()); });
        timed(saving, [&] { scene.save(file); });
        timed(loading, [&] { other.load(file); });
    }
    CHECK(other.write() == scene.write());
    const auto size = fs::file_size(file);
    fs::remove(file);
    const auto median = [](std::vector<double> all) { return std::ranges::sort(all), all[all.size() / 2]; };
    std::println("{} things in families five deep, {} kB: to text {:.1f} ms, saved to the disk {:.1f} ms, loaded {:.1f} ms", order.size(), size / 1000, median(writing), median(saving), median(loading));
}

}  // namespace

int main() {
    test_same_bytes();
    test_ids();
    test_prefabs();
    test_deep();
    test_not_saved();
    test_wrong();
    test_damaged();
    test_files();
    test_cost();
    std::println("scene: all good");
}
