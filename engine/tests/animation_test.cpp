// Bones and their movements: that a packed clip lies where it says, that nobody jumps however often he changes his mind, that every step of a foot is heard
// once, and that a hand gets where it should.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/animation/acting.hpp"
#include "engine/animation/blend.hpp"
#include "engine/animation/clip.hpp"
#include "engine/animation/limb.hpp"
#include "engine/animation/skeleton.hpp"
#include "engine/base/timing.hpp"
#include "engine/measure/heap_count.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

// Anything from 0 to below `most`.
float some(Dice& dice, float most) { return static_cast<float>(dice.next(1U << 20U)) / static_cast<float>(1U << 20U) * most; }

constexpr float kPi = 3.14159265F;

enum : std::uint32_t { hips, spine, head, arm, elbow, hand, thigh, knee, foot, other_thigh, other_knee, other_foot, toes, kBones };
Skeleton make_skeleton() {
    Skeleton out;
    const auto add = [&](const char* name, std::uint32_t parent, Vec3 at, Quat turn = {}) { out.bones.push_back({.name = name, .parent = parent, .rest = {at, turn, 1}, .unbind = {}}); };
    add("hips", kNoBone, {0, 1, 0}), add("spine", hips, {0, 0.2F, 0}, turn_about({1, 0, 0}, 0.1F)), add("head", spine, {0, 0.45F, 0});
    add("arm", spine, {0.2F, 0.35F, 0}, turn_about({0, 0, 1}, -1.2F)), add("elbow", arm, {0.28F, 0, 0}), add("hand", elbow, {0.25F, 0, 0});
    add("thigh", hips, {0.1F, 0, 0}, turn_about({1, 0, 0}, -0.1F)), add("knee", thigh, {0, -0.45F, 0}, turn_about({1, 0, 0}, 0.2F)), add("foot", knee, {0, -0.45F, 0});
    add("other thigh", hips, {-0.1F, 0, 0}, turn_about({1, 0, 0}, -0.1F)), add("other knee", other_thigh, {0, -0.45F, 0}, turn_about({1, 0, 0}, 0.2F)), add("other foot", other_knee, {0, -0.45F, 0});
    add("toes", foot, {0, -0.05F, -0.12F});
    std::vector<BonePose> stood = out.rest();
    stand(out, stood, stood);
    for (std::size_t i = 0; i < stood.size(); ++i) {
        out.bones[i].unbind = inverse(stood[i]);
    }
    return out;
}

// Legs and arms swing once in `seconds`, `wide` radians to each side.
RawClip gait(const Skeleton& skeleton, const char* name, float seconds, float wide) {
    RawClip out{.name = name, .a_second = 60, .moments = {}};
    const int moments = static_cast<int>(std::lround(seconds * 60)) + 1;
    for (int m = 0; m < moments; ++m) {
        const float round = m + 1 == moments ? 0 : static_cast<float>(m) / static_cast<float>(moments - 1) * 2 * kPi;
        std::vector<BonePose> now = skeleton.rest();
        now[hips].at.y += 0.03F * std::cos(2 * round);
        now[hips].turn = turn_about({0, 1, 0}, 0.1F * std::sin(round));
        now[thigh].turn = turn_about({1, 0, 0}, wide * std::sin(round)), now[other_thigh].turn = turn_about({1, 0, 0}, -wide * std::sin(round));
        now[knee].turn = turn_about({1, 0, 0}, -wide * (1 - std::cos(round - 0.5F))), now[other_knee].turn = turn_about({1, 0, 0}, -wide * (1 + std::cos(round - 0.5F)));
        now[arm].turn = now[arm].turn * turn_about({0, 1, 0}, wide * std::sin(round));
        out.moments.insert(out.moments.end(), now.begin(), now.end());
    }
    return out;
}

float farthest(const Skeleton& skeleton, std::span<const BonePose> a, std::span<const BonePose> b, std::uint32_t from = 0, std::uint32_t to = kBones) {
    std::vector<BonePose> one(a.size()), two(b.size());
    stand(skeleton, a, one), stand(skeleton, b, two);
    float most = 0;
    for (std::uint32_t i = from; i < to; ++i) {
        most = std::max({most, length(one[i].at - two[i].at), length(one[i].put({0.1F, 0, 0}) - two[i].put({0.1F, 0, 0})), length(one[i].put({0, 0.1F, 0}) - two[i].put({0, 0.1F, 0}))});
    }
    return most;
}

void test_skeleton(const Skeleton& skeleton) {
    must_fit(skeleton);
    std::vector<BonePose> stood = skeleton.rest();
    stand(skeleton, stood, stood);
    std::vector<Placement> moves(kBones);
    skin(skeleton, stood, moves);
    for (const Placement& move : moves) {  // at rest the skin lies as it was modelled
        CHECK(length(move.put({0.3F, 1.2F, -0.1F}) - Vec3{0.3F, 1.2F, -0.1F}) < 1e-6F);
    }
    const BonePose pose{{1, 2, 3}, evened({0.1F, 0.7F, -0.2F, 0.6F}), 2.5F}, none = pose * inverse(pose);
    CHECK(length(none.at) < 1e-5F && std::abs(none.size - 1) < 1e-6F && std::abs(std::abs(none.turn.w) - 1) < 1e-6F);

    CHECK(skeleton.bone("knee") == knee && !skeleton.find("tail"));
    CHECK(throws<std::invalid_argument>([&] { (void)skeleton.bone("tail"); }));
    const auto wrong = [&](auto change) {
        Skeleton copy = skeleton;
        change(copy);
        return throws<std::invalid_argument>([&] { must_fit(copy); });
    };
    CHECK(wrong([](Skeleton& s) { s.bones[3].parent = 3; }) && wrong([](Skeleton& s) { s.bones[3].rest.turn = {0, 0, 0, 0}; }) && wrong([](Skeleton& s) { s.bones[3].rest.at.x = std::nanf(""); }));
    CHECK(wrong([](Skeleton& s) { s.bones[3].unbind.size = 0; }) && wrong([](Skeleton& s) { s.bones.resize(257); }));
}

void test_mixed() {  // the shorter way round, whichever of its two names a turn has, and never far from an even one
    Dice dice;
    float most = 0;
    const auto any = [&] { return evened({some(dice, 1) - 0.5F, some(dice, 1) - 0.5F, some(dice, 1) - 0.5F, some(dice, 1) - 0.5F}); };
    for (int i = 0; i < 20000; ++i) {
        const Quat a = any(), b = any(), other{-b.x, -b.y, -b.z, -b.w};
        const float part = some(dice, 1);
        const Quat c = mixed(a, b, part), d = mixed(a, other, part), even = between(a, b, part);
        const auto apart = [](Quat p, Quat q) { return 2 * std::acos(std::min(std::abs(dot(p, q)), 1.0F)); };
        CHECK(std::abs(dot(c, d)) > 0.99999F && std::abs(dot(c, c) - 1) < 1e-5F);
        CHECK(apart(a, c) <= apart(a, b) + 2e-3F && apart(c, b) <= apart(a, b) + 2e-3F);
        most = std::max(most, apart(c, even));
    }
    CHECK(most < 0.15F);
    std::println("mixed: at most {:.1f} degrees from an even turn, for turns up to 180 degrees apart", static_cast<double>(most) * 57.3);
}

void test_clip(const Skeleton& skeleton) {
    const RawClip raw = gait(skeleton, "walk", 1.2F, 0.6F);
    for (const float most : {0.0005F, 0.001F, 0.005F}) {
        const Clip clip(skeleton, raw, most);
        // Reckoned here once more, and between the moments of the raw one too.
        float off = 0;
        std::vector<BonePose> now(kBones), real(kBones);
        for (std::size_t half = 0; half <= 2 * (raw.moments.size() / kBones - 1); ++half) {
            const std::size_t m = half / 2;
            for (std::size_t b = 0; b < kBones; ++b) {
                real[b] = half % 2 == 0 ? raw.moments[m * kBones + b] : mixed(raw.moments[m * kBones + b], raw.moments[(m + 1) * kBones + b], 0.5F);
            }
            clip.sample(static_cast<float>(half) / 120, now);
            off = std::max(off, farthest(skeleton, now, real));
        }
        CHECK(clip.off() <= most && off <= most * 1.15F && clip.off() > 0);
        std::println("a walk of 1.2 s with {} bones: {} bytes instead of {}, at most {:.2f} mm off ({:.2f} allowed)", int{kBones}, clip.bytes(), raw.moments.size() * sizeof(BonePose), static_cast<double>(off) * 1000, static_cast<double>(most) * 1000);
        CHECK(clip.bytes() * 5 < raw.moments.size() * sizeof(BonePose));
    }
    const Clip clip(skeleton, raw);
    CHECK(std::abs(clip.seconds() - 1.2F) < 1e-6F && clip.bones() == kBones);
    std::vector<BonePose> a(kBones), b(kBones);
    clip.sample(-5, a), clip.sample(0, b);
    CHECK(a == b);
    clip.sample(std::nanf(""), a);
    CHECK(a == b);
    clip.sample(1e9F, a), clip.sample(1.2F, b);
    CHECK(a == b);

    RawClip still{.name = "still", .a_second = 30, .moments = {}};
    for (int i = 0; i < 300; ++i) {
        const auto rest = skeleton.rest();
        still.moments.insert(still.moments.end(), rest.begin(), rest.end());
    }
    const Clip quiet(skeleton, still);
    CHECK(quiet.bytes() == kBones * 3 * (32 + 8));  // one moment for all
    RawClip none{.name = "nothing turns", .moments = std::vector<BonePose>(std::size_t{2} * kBones)};
    std::vector<BonePose> all(kBones);
    Clip(skeleton, none).sample(0, all);
    for (const BonePose& pose : all) {
        CHECK(pose == BonePose{});  // to the last bit: a hair in each bone would add up along the chain
    }
    const auto refused = [&](RawClip wrong, float most) { return throws<std::invalid_argument>([&] { const Clip c(skeleton, wrong, most); }); };
    CHECK(refused(raw, 1e-7F) && !refused(raw, 0.001F) && refused(raw, 0));
    RawClip wrong = raw;
    wrong.moments.pop_back();
    CHECK(refused(wrong, 0.001F));
    wrong = raw, wrong.moments[50].at.y = std::nanf("");
    CHECK(refused(wrong, 0.001F));
    wrong = raw, wrong.moments[50].turn = {}, wrong.moments[50].turn.w = 2;
    CHECK(refused(wrong, 0.001F));
    wrong = raw, wrong.moments.resize(kBones);
    CHECK(refused(wrong, 0.001F));
    Clip marked(skeleton, raw);
    CHECK(throws<std::invalid_argument>([&] { marked.mark(1.3F, 1); }) && throws<std::invalid_argument>([&] { marked.mark(std::nanf(""), 1); }));
}

void test_blend(const Skeleton& skeleton) {
    const std::vector<float> mask = mask_from(skeleton, spine, 2);
    CHECK(mask[hips] == 0 && mask[spine] == 0.5F && mask[head] == 1 && mask[hand] == 1 && mask[toes] == 0);
    const Clip clip(skeleton, gait(skeleton, "walk", 1.2F, 0.6F));
    std::vector<BonePose> walks(kBones), into = skeleton.rest(), more(kBones);
    const std::vector<BonePose> rest = skeleton.rest();
    clip.sample(0.4F, walks);
    blend(walks, 1, mask, into);
    CHECK(into[hips] == rest[hips] && into[foot] == rest[foot] && into[arm] == walks[arm]);
    difference(rest, walks, more);
    into = rest, add(more, 1, {}, into);
    CHECK(farthest(skeleton, into, walks) < 1e-5F);
    into = walks, add(more, 0, {}, into);
    CHECK(into == walks);
}

struct Clips {
    Clip idle, walk, run, jump, wave;
    explicit Clips(const Skeleton& skeleton) : idle(skeleton, gait(skeleton, "idle", 2, 0.02F)), walk(skeleton, gait(skeleton, "walk", 1.2F, 0.5F)), run(skeleton, gait(skeleton, "run", 0.7F, 0.9F)), jump(skeleton, gait(skeleton, "jump", 0.6F, 1.2F)), wave(skeleton, gait(skeleton, "wave", 0.8F, 1.0F)) {
        for (Clip* const clip : {&walk, &run}) {
            clip->mark(0, 1), clip->mark(clip->seconds() / 2, 2);
        }
        jump.mark(jump.seconds(), 3);
    }
};
enum : std::uint32_t { speed, jumps, waves };
Role make_role(const Skeleton& skeleton, const Clips& clips) {
    Role role{.skeleton = &skeleton, .inputs = {"speed", "jumps", "waves"}, .layers = {}};
    role.layers.push_back({.states = {{.name = "goes", .clips = {{&clips.idle, 0}, {&clips.walk, 1.4F}, {&clips.run, 4}}, .input = speed}, {.name = "jumps", .clips = {{&clips.jump}}, .loops = false}},
                           .transitions = {{.from = 0, .to = 1, .seconds = 0.1F, .when = {{jumps, Is::told}}}, {.from = 1, .to = 0, .seconds = 0.2F, .when = {{0, Is::over}}}}, .mask = {}});
    role.layers.push_back({.states = {{.name = "nothing", .clips = {}}, {.name = "waves", .clips = {{&clips.wave}}}},
                           .transitions = {{.from = 0, .to = 1, .seconds = 0.3F, .when = {{waves, Is::above, 0.5F}}}, {.from = 1, .to = 0, .seconds = 0.3F, .when = {{waves, Is::below, 0.5F}}}}, .mask = mask_from(skeleton, arm)});
    must_fit(role);
    return role;
}

void test_role(const Skeleton& skeleton, const Clips& clips) {
    const auto wrong = [&](auto change) {
        Role role = make_role(skeleton, clips);
        change(role);
        return throws<std::invalid_argument>([&] { must_fit(role); });
    };
    CHECK(wrong([](Role& r) { r.layers.clear(); }) && wrong([](Role& r) { r.layers[0].transitions[0].to = 2; }) && wrong([](Role& r) { r.layers[0].transitions[0].when[0].input = 3; }) && wrong([](Role& r) { r.layers[0].transitions[0].when.clear(); }));
    CHECK(wrong([](Role& r) { r.layers[0].states[0].input = 9; }) && wrong([](Role& r) { r.layers[0].states[0].clips[1].at = 5; }) && wrong([](Role& r) { r.layers[0].states[0].speed = 0; }) && wrong([](Role& r) { r.layers[1].mask.pop_back(); }));
}

void test_acting(const Skeleton& skeleton, const Clips& clips) {
    const Role role = make_role(skeleton, clips);
    std::vector<Heard> heard;
    {  // between walk and run: so much of each, at the same place of the round, in a time between both
        Acting acting(role);
        acting.set(speed, 2.7F);
        acting.step(0, heard);
        const float round = clips.walk.seconds() + (clips.run.seconds() - clips.walk.seconds()) * 0.5F;
        acting.step(round * 0.3F, heard);
        std::vector<BonePose> a(kBones), b(kBones);
        clips.walk.sample(0.3F * clips.walk.seconds(), a), clips.run.sample(0.3F * clips.run.seconds(), b);
        blend(b, 0.5F, {}, a);
        CHECK(farthest(skeleton, a, acting.stance()) < 1e-4F);
    }
    {  // every foot is heard once, however long the steps are
        Dice dice;
        Acting acting(role);
        acting.set(speed, 1.4F), heard.clear();
        double time = 0;
        while (time < 600) {
            const float step = some(dice, 4) < 1 ? some(dice, 3) : some(dice, 0.05F);
            acting.step(step, heard), time += static_cast<double>(step);
        }
        const auto rounds = static_cast<std::size_t>(time / 1.2 * 2);
        CHECK(heard.size() >= rounds && heard.size() <= rounds + 2);
        for (std::size_t i = 0; i < heard.size(); ++i) {
            CHECK(heard[i].what == 1 + i % 2 && heard[i].layer == 0);
        }
    }
    {  // paced: a round takes as long as its stride needs, so that no foot slides
        Role paced = make_role(skeleton, clips);
        paced.layers[0].states[0].paced = true;
        must_fit(paced);
        for (const auto& [fast, stride] : {std::pair{0.35F, 0.42F}, {0.7F, 0.84F}, {1.4F, 1.68F}, {2.7F, 2.24F}, {4.0F, 2.8F}, {6.0F, 2.8F}}) {  // metres in a round, of so much of each clip
            Acting acting(paced);
            acting.set(speed, fast), heard.clear();
            for (int i = 0; i < 60 * 60; ++i) {
                acting.step(1 / 60.0F, heard);
            }
            CHECK(std::abs(static_cast<float>(heard.size()) / 2 - fast * 60 / stride) < 1.1F);
        }
        paced.layers[0].states[0].clips.front().at = -1;
        CHECK(throws<std::invalid_argument>([&] { must_fit(paced); }));
    }
    {  // a jump begins at once, comes to its end, tells it once and goes back by itself
        Acting acting(role);
        heard.clear(), acting.tell(jumps), acting.step(1 / 60.0F, heard);
        CHECK(acting.state() == 1 && acting.fading() > 0 && acting.fading() < 1);
        int steps = 1;
        for (; acting.state() == 1; ++steps) {
            acting.step(1 / 60.0F, heard);
            CHECK(steps < 100);
        }
        CHECK(std::abs(static_cast<float>(steps) / 60 - 0.4F) < 0.04F);  // so that the fade ends with it
        for (int i = 0; i < 60; ++i) {
            acting.step(1 / 60.0F, heard);
        }
        CHECK(acting.state() == 0 && acting.fading() == 1);
        acting.step(1 / 60.0F, heard);
        CHECK(acting.state() == 0);  // what was told is forgotten
    }
    {  // who waves goes on walking as before
        Acting waves_too(role), only_walks(role);
        waves_too.set(speed, 1.4F), only_walks.set(speed, 1.4F), waves_too.set(waves, 1);
        for (int i = 0; i < 100; ++i) {
            waves_too.step(1 / 60.0F, heard), only_walks.step(1 / 60.0F, heard);
            CHECK(farthest(skeleton, waves_too.stance(), only_walks.stance(), thigh, kBones) == 0);
        }
        CHECK(farthest(skeleton, waves_too.stance(), only_walks.stance(), arm, hand + 1) > 0.05F);
    }
}

// Whoever changes his mind sixty times a second still never jumps. A bone may be fast; but in steps an eighth as long it then goes an eighth as far, and
// a jump would stay as wide as it is.
float widest_step(const Skeleton& skeleton, const Role& role, int every, int finer) {
    Dice dice;
    Acting acting(role, 3);
    std::vector<Heard> heard;
    std::vector<BonePose> last(acting.stance().begin(), acting.stance().end());
    float most = 0, going = 0, now = 0;
    for (int i = 0; i < 6000; ++i) {
        going = some(dice, 10) < 1 ? some(dice, 5) : going;
        acting.set(waves, some(dice, 1) < 0.5F ? 0.0F : 1.0F);
        if (some(dice, 1) < 0.1F) {
            acting.tell(jumps);
        }
        for (int part = 0; part < finer; ++part) {
            now += std::clamp(going - now, -0.15F, 0.15F) / static_cast<float>(finer);  // it speeds up softly, as in a game
            acting.set(speed, now);
            acting.step(1 / (60.0F * static_cast<float>(finer)), heard, every);
            most = std::max(most, farthest(skeleton, acting.stance(), last));
            std::ranges::copy(acting.stance(), last.begin());
        }
    }
    return most;
}
void test_no_jumps(const Skeleton& skeleton, const Clips& clips) {
    const Role role = make_role(skeleton, clips);
    for (const int every : {1, 2, 4, 8}) {
        const float wide = widest_step(skeleton, role, every, 1), fine = widest_step(skeleton, role, every, 8);
        std::println("reckoned every {} steps, changing his mind all the time: at most {:.1f} cm in a step, and {:.1f} in an eighth of it", every, static_cast<double>(wide) * 100, static_cast<double>(fine) * 100);
        CHECK(fine < wide / 3);
    }
    // From one rate to another, too: who comes near catches up on what he was late, but not in one step.
    const auto widest = [&](auto rate) {
        Acting acting(role, 5);
        acting.set(speed, 1.4F);
        std::vector<Heard> heard;
        std::vector<BonePose> last;
        float most = 0;
        for (int i = 0; i < 6000; ++i) {
            acting.step(1 / 60.0F, heard, rate(i));
            most = std::max(most, i < 60 ? 0 : farthest(skeleton, acting.stance(), last));
            last.assign(acting.stance().begin(), acting.stance().end());
        }
        return most;
    };
    const float always = widest([](int) { return 1; }), changing = widest([](int i) { return every_so_many(std::abs(static_cast<float>(i % 601) - 300) / 4); });
    std::println("a walk goes {:.1f} cm in a step, and {:.1f} for someone who comes from 75 m away and goes there again", static_cast<double>(always) * 100, static_cast<double>(changing) * 100);
    CHECK(changing < always * 3.5F);
}

void test_limb(const Skeleton& skeleton) {
    Dice dice;
    float most = 0;
    for (int i = 0; i < 20000; ++i) {
        std::vector<BonePose> stance = skeleton.rest();
        for (BonePose& pose : stance) {
            pose.turn = evened(pose.turn * turn_about(unit(Vec3{some(dice, 2) - 1, some(dice, 2) - 1, 1.1F}), some(dice, 1) - 0.5F));
        }
        std::vector<BonePose> stood(kBones);
        stand(skeleton, stance, stood);
        const std::vector<BonePose> before = stood;
        const Limb leg{thigh, knee, foot};
        const Vec3 hip = stood[thigh].at, way = unit(Vec3{some(dice, 2) - 1, -1.5F, some(dice, 2) - 1}), bends{0, 0, -1};
        const float far = some(dice, 1.3F);
        const Vec3 goal = hip + way * far;
        reach(skeleton, leg, goal, bends, 1, stance, stood);
        const float as_near = std::max(far - 0.9F, 0.0F);
        const float off = length(stood[foot].at - goal) - as_near;
        most = std::max(most, off);
        CHECK(std::abs(length(stood[knee].at - hip) - 0.45F) < 1e-5F && std::abs(length(stood[foot].at - stood[knee].at) - 0.45F) < 1e-5F);
        CHECK(std::abs(dot(stood[foot].turn, before[foot].turn)) > 0.9999F);  // the sole stays as it was
        if (far < 0.85F && far > 0.05F) {                                      // and the knee points forward
            const Vec3 aside = stood[knee].at - (hip + stood[foot].at) * 0.5F;
            CHECK(dot(aside, bends) > 0);
        }
        std::vector<BonePose> again(kBones);
        stand(skeleton, stance, again);
        CHECK(length(again[toes].at - stood[toes].at) < 1e-5F && stood[arm] == before[arm]);
    }
    CHECK(most < 3e-4F);
    std::println("a foot stands at most {:.2f} mm from where it should", static_cast<double>(most) * 1000);
    std::vector<BonePose> stance = skeleton.rest(), stood(kBones);
    stand(skeleton, stance, stood);
    const std::vector<BonePose> as_it_was = stance;
    reach(skeleton, {thigh, knee, foot}, {0.1F, 0.5F, 0}, {0, 0, -1}, 0, stance, stood);
    CHECK(stance == as_it_was);
    reach(skeleton, {thigh, knee, foot}, stood[thigh].at, {0, 0, -1}, 1, stance, stood);  // a goal in the hip itself: nothing breaks
    for (const BonePose& pose : stood) {
        CHECK(std::isfinite(dot(pose.at, pose.at)));
    }
}

// One foot on a kerb, one on a slope below, and then in the air.
void test_feet(const Skeleton& skeleton) {
    const std::array legs{Limb{thigh, knee, foot}, Limb{other_thigh, other_knee, other_foot}};
    Feet feet(skeleton, hips, legs);
    const Vec3 slope = unit({0, 1, 0.3F});
    const std::array<Feet::Ground, 2> grounds{{{0.12F, {0, 1, 0}}, {-0.2F, slope}}};
    std::vector<BonePose> level = skeleton.rest(), stance, stood(kBones);
    // As somebody stands: the knees a little bent, so that a leg can still grow longer.
    level[thigh].turn = level[other_thigh].turn = turn_about({1, 0, 0}, 0.25F), level[knee].turn = level[other_knee].turn = turn_about({1, 0, 0}, -0.5F);
    std::vector<BonePose> as_made(kBones), rest = skeleton.rest();
    stand(skeleton, rest, rest), stand(skeleton, level, as_made);
    level[hips].at.y -= as_made[foot].at.y - rest[foot].at.y;  // bent knees, and still on the ground
    stand(skeleton, level, as_made);
    float jumped = 0;
    Vec3 last = as_made[foot].at;
    const auto play = [&](std::span<const Feet::Ground> on, float share, int steps) {
        for (int i = 0; i < steps; ++i) {
            stance = level;
            stand(skeleton, stance, stood);
            feet.stand_on(on, share, 1 / 60.0F, stance, stood);
            jumped = std::max(jumped, length(stood[foot].at - last)), last = stood[foot].at;
        }
    };
    play(grounds, 1, 120);
    CHECK(std::abs(stood[foot].at.y - as_made[foot].at.y - 0.12F) < 1e-3F && std::abs(stood[other_foot].at.y - as_made[other_foot].at.y + 0.2F) < 1e-3F);
    CHECK(std::abs(stood[hips].at.y - as_made[hips].at.y + 0.2F) < 1e-3F);
    CHECK(length(turned(stood[other_foot].turn * back(as_made[other_foot].turn), {0, 1, 0}) - slope) < 0.01F);  // the sole lies on the slope
    std::vector<BonePose> again(kBones);
    stand(skeleton, stance, again);
    CHECK(length(again[toes].at - stood[toes].at) < 1e-5F);
    const std::array<Feet::Ground, 2> nothing{{{-3, {0, 1, 0}}, {-3, {0, 1, 0}}}};  // it looks down from a roof
    play(nothing, 1, 120);
    CHECK(length(stood[foot].at - as_made[foot].at) < 1e-3F && length(stood[other_foot].at - as_made[other_foot].at) < 1e-3F);
    play(grounds, 0, 120);
    CHECK(length(stood[foot].at - as_made[foot].at) < 1e-3F);
    CHECK(jumped < 0.05F);
}

// What a crowd costs, near and far, and that it asks nothing of the heap.
void measure(const Skeleton& small, const Clips&) {
    // As many bones as a person in a game: the small one five times over.
    Skeleton skeleton;
    for (std::uint32_t copy = 0; copy < 5; ++copy) {
        for (Bone bone : small.bones) {
            bone.parent = bone.parent == kNoBone ? (copy == 0 ? kNoBone : 0) : bone.parent + copy * kBones;
            skeleton.bones.push_back(bone);
        }
    }
    const auto five = [&](const char* name, float seconds, float wide) {
        const RawClip one = gait(small, name, seconds, wide);
        RawClip out{.name = one.name, .a_second = one.a_second, .moments = {}};
        for (std::size_t m = 0; m < one.moments.size(); m += kBones) {
            for (int copy = 0; copy < 5; ++copy) {
                out.moments.insert(out.moments.end(), one.moments.begin() + static_cast<std::ptrdiff_t>(m), one.moments.begin() + static_cast<std::ptrdiff_t>(m + kBones));
            }
        }
        return Clip(skeleton, out);
    };
    const Clip idle = five("idle", 2, 0.02F), walk = five("walk", 1.2F, 0.5F), run = five("run", 0.7F, 0.9F);
    const Role role{.skeleton = &skeleton, .inputs = {"speed"}, .layers = {{.states = {{.name = "goes", .clips = {{&idle, 0}, {&walk, 1.4F}, {&run, 4}}, .input = 0}}, .transitions = {}, .mask = {}}}};
    std::vector<Acting> crowd;
    for (std::uint32_t i = 0; i < 400; ++i) {
        crowd.emplace_back(role, i);
        crowd.back().set(0, static_cast<float>(i % 40) / 10);
    }
    std::vector<Heard> heard;
    heard.reserve(1000);
    std::array<double, 2> took{};
    for (std::size_t far = 0; far < 2; ++far) {
        const auto asked = heap::of_this_thread().asked;
        double best = 1e9;
        for (int i = 0; i < 40; ++i) {
            heard.clear();
            const Stopwatch watch;
            for (int step = 0; step < 8; ++step) {
                for (Acting& acting : crowd) {
                    acting.step(1 / 60.0F, heard, far == 0 ? 1 : 8);
                }
            }
            best = std::min(best, watch.milliseconds() / 8);
        }
        took[far] = best * 1000 / static_cast<double>(crowd.size());
        CHECK(heap::of_this_thread().asked == asked);
    }
    std::println("someone with {} bones between walk and run: {:.2f} us in a step, far away {:.2f} us; {} KB each", skeleton.bones.size(), took[0], took[1], crowd[0].bytes() / 1024);
    CHECK(kWatched || took[1] * 1.5 < took[0]);
    CHECK(every_so_many(3) == 1 && every_so_many(20) == 2 && every_so_many(40) == 4 && every_so_many(500) == 8);
}

}  // namespace

int main() {
    const Skeleton skeleton = make_skeleton();
    test_skeleton(skeleton), test_mixed(), test_clip(skeleton), test_blend(skeleton), test_limb(skeleton), test_feet(skeleton);
    const Clips clips(skeleton);
    test_role(skeleton, clips), test_acting(skeleton, clips), test_no_jumps(skeleton, clips);
    measure(skeleton, clips);
}
