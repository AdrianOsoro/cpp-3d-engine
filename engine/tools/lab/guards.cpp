// Guards who walk their rounds, and thieves who sneak from corner to corner between them. What each of them does stands in the two texts below. A guard who
// is not sure stops and looks, one who is sure runs after the thief, and one who has lost them goes where they saw them last. Over each head stands
// what it is doing and how sure it is, and lines show what it sees, where it goes and which place it has in mind.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "engine/minds/choices.hpp"
#include "engine/minds/keep_apart.hpp"
#include "engine/minds/senses.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/rigid/people/way_queue.hpp"
#include "engine/tools/lab/bodies.hpp"
#include "engine/tools/lab/checkered_land.hpp"
#include "engine/tools/lab/scene.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr std::string_view kGuardText = R"(
patrol
  score 0.2
look                       # was there something?
  score 0.5
  when sure 0.1 to 0.25
  stays 0.7
search                     # goes where it was
  score 0.7
  when sure 0.4 to 0.6
  when searched 5 to 4
  stays 1
chase
  score 1
  when sure 0.9 to 1
  when ago 1.5 to 0.5      # seconds since it last saw them
)";
constexpr std::string_view kThiefText = R"(
sneak
  score 0.3
wait                       # behind the wall, until the guard is gone
  score 0.5
  when danger 0.15 to 0.4
  when waited 4 to 3
run
  score 1
  when danger 0.4 to 0.7
  stays 2.5
)";
constexpr std::array<std::string_view, 3> kGuardKnows{"sure", "ago", "searched"};
constexpr std::array<std::string_view, 2> kThiefKnows{"danger", "waited"};

constexpr float kHalf = 18, kSeconds = 1.0F / 60, kFar = 9.5F, kWide = 0.6F, kEyes = 1.6F;
constexpr int kEnd = 3600;  // steps
constexpr std::size_t kPlaces = 60;

float land(float x, float z) { return 0.25F * (1 + std::sin(x * 0.3F) * std::cos(z * 0.35F)); }

class Guards final : public Scene {
public:
    explicit Guards(Host& host) : jobs_(host.jobs()), painter_(host.painter()), bodies_(host.painter()) {
        constexpr Colour kStone{176, 170, 160}, kLow{150, 120, 90};
        for (const auto& [x0, z0, x1, z1] : {std::array{-10.0F, -9.0F, -9.6F, -1.0F}, {-10.0F, -9.0F, -3.0F, -8.6F}, {-3.4F, -9.0F, -3.0F, -5.0F}, {3.0F, -11.0F, 3.4F, -4.0F}, {3.0F, -4.4F, 9.0F, -4.0F}, {-6.0F, 4.0F, 1.0F, 4.4F}, {0.6F, 4.0F, 1.0F, 11.0F}, {7.0F, 2.0F, 7.4F, 10.0F}, {-12.0F, 9.0F, -7.0F, 9.4F}}) {
            block({x0, 0, z0}, {x1, 2.7F, z1}, kStone);
        }
        for (const auto& [x0, z0, x1, z1] : {std::array{-3.0F, -1.2F, 2.5F, -0.8F}, {10.0F, -0.5F, 14.0F, -0.1F}, {-14.0F, 3.0F, -13.6F, 7.0F}, {-6.0F, 12.0F, -1.5F, 12.4F}}) {
            block({x0, 0, z0}, {x1, 1.6F, z1}, kLow);  // over these one sees a head
        }
        const auto add = [&](bool guards, std::vector<Vec2> round) {
            const Place here = on_land(round.front());
            people_.push_back({.walker = rigid::Walker(here), .guards = guards, .round = std::move(round), .before = here, .goal = here});
        };
        add(true, {{-13, -12}, {0, -13}, {0, -3}, {-7, 1}});
        add(true, {{13, -12}, {12, 5}, {5, 0}, {6, -8}});
        add(true, {{-14, 14}, {3, 14}, {-3, 7}, {-10, 6}});
        add(true, {{12, 13}, {4, 6}, {4, 1}, {10, 12}});
        guards_ = people_.size();
        add(false, {{-6.5F, -6}, {2, -9}, {13, -7}, {9, 7}, {-2, 9}, {-15, 0}});
        add(false, {{3, 9}, {-10, 12}, {-12, -4}, {5.5F, -9}, {14, 2}});
        for (Person& p : people_) {
            p.goal = on_land(p.round[p.at_corner = 1]);
        }
    }

    View view() const override { return {{2, 20.5, 20}, {-0.3, 0, 1.2}}; }

    void step() override {
        ++steps_;
        ways_.step(world_, kPlaces, [&](std::uint32_t who) { return std::pair{people_[who].walker.feet(), people_[who].goal}; },
                   [&](std::uint32_t who, rigid::Way&& way) { people_[who].way = std::move(way), people_[who].on = {}, people_[who].asks = false; });
        sense();
        for (std::size_t i = 0; i < people_.size(); ++i) {
            think(i);
        }
        walk();
        world_.step(kSeconds, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        bodies_.begin();
        std::uint64_t who = 0;
        for (const Shown& s : shown_) {
            bodies_.draw(picture, s.solid, world_.where(s.id), s.colour, false, ++who);
        }
        for (std::size_t i = 0; i < people_.size(); ++i) {
            const Person& p = people_[i];
            const Transform feet = between({p.before, {}}, {p.walker.feet(), {}}, static_cast<float>(share));
            bodies_.draw(picture, kBody, {feet.at + Vec3{0, 0.9F, 0}, {}}, colour_of(p), false, ++who);
            bodies_.draw(picture, {.half = {0.16F, 0.06F, 0.1F}}, {feet.at + Vec3{0, kEyes, 0} + p.ahead * 0.27F, turn_from_to({0, 0, 1}, p.ahead)}, {30, 32, 36}, false, ++who);
            if (shows_minds_) {
                draw_mind(picture, i, feet.at);
            }
        }
        bodies_.end(land_.seen_from(picture.camera.eye));
    }
    void knobs(Knobs& knobs) override {
        knobs.tick("what they think", shows_minds_);
        knobs.say("chases", std::format("{} begun, {} lost, {} caught", chases_, lost_, caught_).c_str());
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const Person& p : people_) {
            const Place at = p.walker.feet();
            all = mix(mix(mix(mix(all, at.x), at.y), at.z), p.does.choice);
        }
        return all;
    }

    std::string wrong() const override {
        for (std::size_t i = 0; i < guards_; ++i) {
            const Person& p = people_[i];
            if (p.does.choice == kChase && p.does.since == 0 && (guard_senses_.of(i).empty() || guard_senses_.of(i).front().sure < 0.85F)) {
                return std::format("guard {} runs after somebody it is not sure of", i);
            }
        }
        for (std::size_t i = 0; i < people_.size(); ++i) {
            const Place at = people_[i].walker.feet();
            if (at.y < static_cast<double>(land(static_cast<float>(at.x), static_cast<float>(at.z))) - 0.05) {
                return std::format("{} is in the ground", i);
            }
        }
        if (steps_ == kEnd && (chases_ < 2 || lost_ < 1)) {
            return std::format("{} chases and {} lost: that shows little", chases_, lost_);
        }
        return {};
    }

private:
    static constexpr rigid::Solid kBody{.shape = rigid::Shape::capsule, .half = {0.3F, 0.6F, 0}};
    enum GuardDoes : std::uint32_t { kPatrol, kLook, kSearch, kChase };  // in the order of the texts
    enum ThiefDoes : std::uint32_t { kSneak, kWait, kRun };
    struct Shown {
        rigid::BodyId id;
        rigid::Solid solid;
        Colour colour;
    };
    struct Person {
        rigid::Walker walker;
        bool guards;
        std::vector<Vec2> round;
        Place before, goal;
        std::size_t at_corner = 0;
        rigid::Way way{};
        rigid::OnTheWay on{};
        Decision does{};
        Vec3 ahead{0, 0, 1};
        float sure = 0, searched = 0, waited = 0, caught = 0, asked_ago = 1;
        bool asks = false;
    };

    static Place on_land(Vec2 at) { return Place{} + Vec3{at.x, land(at.x, at.z) + 0.02F, at.z}; }
    static float flat(const Place& a, const Place& b) { return std::hypot(static_cast<float>(a.x - b.x), static_cast<float>(a.z - b.z)); }

    void sense() {
        guards_eyes_.clear(), thieves_eyes_.clear(), guards_seen_.clear(), thieves_seen_.clear(), steps_heard_.clear();
        for (const Person& p : people_) {
            const Place feet = p.walker.feet();
            const Watcher eyes{.eyes = feet + Vec3{0, kEyes, 0}, .ahead = p.ahead, .far = kFar, .wide = p.guards ? kWide : 2.2F};  // thieves look over their shoulders
            const Visible seen{.middle = feet + Vec3{0, 0.9F, 0}, .shows = p.caught > 0 ? 0.0F : 1.0F};
            (p.guards ? guards_eyes_ : thieves_eyes_).push_back(eyes);
            if (!p.guards && p.caught <= 0 && length(p.walker.velocity()) > 2) {  // who runs is heard
                steps_heard_.push_back({.at = seen.middle, .carries = 9, .by = static_cast<std::uint32_t>(thieves_seen_.size())});
            }
            (p.guards ? guards_seen_ : thieves_seen_).push_back(seen);
        }
        const Senses::IsClear is_clear = [&](const Place& from, const Place& to, std::uint32_t, std::uint32_t) { return !world_.first_on(from, to - from); };
        guard_senses_.step(guards_eyes_, thieves_seen_, steps_heard_, kSeconds, jobs_, is_clear);
        thief_senses_.step(thieves_eyes_, guards_seen_, {}, kSeconds, jobs_, is_clear);
    }

    void think(std::size_t i) {
        Person& p = people_[i];
        p.asked_ago += kSeconds;
        p.guards ? think_as_guard(i, p) : think_as_thief(i, p);
        if (p.on.stuck() && !p.asks) {
            ask(i);
        }
    }
    void think_as_guard(std::size_t i, Person& p) {
        const std::span<const Noticed> known = guard_senses_.of(i);
        const Noticed nobody{.ago = 99, .at = {}}, &one = known.empty() ? nobody : known.front();
        p.sure = one.sure;
        p.searched = p.does.choice == kSearch && p.on.done(p.way) && !p.asks ? p.searched + kSeconds : p.does.choice == kSearch ? p.searched : std::max(p.searched - kSeconds * 0.5F, 0.0F);
        const std::uint32_t before = p.does.choice;
        p.does = guard_does_.decide(std::array{one.sure, one.ago, p.searched}, p.does, kSeconds);
        const bool is_new = p.does.choice != before;
        chases_ += is_new && p.does.choice == kChase ? 1 : 0;
        lost_ += is_new && before == kChase ? 1 : 0;
        switch (p.does.choice) {
            case kPatrol:
                go_round(i, is_new);
                break;
            case kLook:
                turn_to(p, one.at);
                break;
            case kSearch:
                if (is_new || flat(p.goal, one.at) > 1) {
                    go(i, one.at);
                } else if (p.on.done(p.way)) {  // there: looks about
                    turn_by(p, 2.2F * kSeconds);
                }
                break;
            default:
                if (is_new || (p.asked_ago > 0.3F && flat(p.goal, one.at) > 0.5F)) {
                    go(i, one.at);
                }
                catch_near(p, one.who);
                break;
        }
    }
    void catch_near(const Person& guard, std::uint32_t thief) {
        Person& p = people_[guards_ + thief];
        if (p.caught <= 0 && flat(guard.walker.feet(), p.walker.feet()) < 0.9F) {
            p.caught = 4, ++caught_;
        }
    }
    void think_as_thief(std::size_t i, Person& p) {
        if (p.caught > 0) {
            if ((p.caught -= kSeconds) <= 0) {
                begin_again(i, p);
            }
            return;
        }
        float danger = 0;
        const Noticed* from = nullptr;
        for (const Noticed& one : thief_senses_.of(i - guards_)) {
            const float is = one.sure * std::clamp(1.5F - flat(one.at, p.walker.feet()) / 10, 0.0F, 1.0F) * std::clamp(1.5F - one.ago * 0.5F, 0.0F, 1.0F);
            if (is > danger) {
                danger = is, from = &one;
            }
        }
        p.sure = danger;
        p.waited = p.does.choice == kWait ? p.waited + kSeconds : std::max(p.waited - kSeconds, 0.0F);
        const std::uint32_t before = p.does.choice;
        p.does = thief_does_.decide(std::array{danger, p.waited}, p.does, kSeconds);
        const bool is_new = p.does.choice != before;
        if (p.does.choice == kSneak) {
            go_round(i, is_new);
        } else if (p.does.choice == kRun && from != nullptr && (is_new || p.on.done(p.way))) {
            std::size_t best = 0;  // to the corner of its round that is far from the guard and not on the other side of them
            float most = -1e9F;
            for (std::size_t k = 0; k < p.round.size(); ++k) {
                const Place there = on_land(p.round[k]);
                const Vec3 to = there - p.walker.feet(), guard = from->at - p.walker.feet();
                const float is = flat(there, from->at) - 0.4F * length(to) - 8 * std::max(dot(unit(to + Vec3{0.001F, 0, 0}), unit(guard)), 0.0F);
                if (is > most) {
                    most = is, best = k;
                }
            }
            p.at_corner = best;
            go(i, on_land(p.round[best]));
        }
    }

    // They put it out at the corner of its round that is farthest from all guards.
    void begin_again(std::size_t i, Person& p) {
        float most = -1;
        for (std::size_t k = 0; k < p.round.size(); ++k) {
            float least = 1e9F;
            for (std::size_t g = 0; g < guards_; ++g) {
                least = std::min(least, flat(on_land(p.round[k]), people_[g].walker.feet()));
            }
            if (least > most) {
                most = least, p.at_corner = k;
            }
        }
        p.walker = rigid::Walker(on_land(p.round[p.at_corner]));
        p.before = p.walker.feet(), p.way = {}, p.on = {}, p.does = {}, p.waited = 0;
        thief_senses_.forget(i - guards_);
        for (std::size_t g = 0; g < guards_; ++g) {
            guard_senses_.forget(g);  // it is a new game
        }
        p.at_corner = (p.at_corner + 1) % p.round.size();
        go(i, on_land(p.round[p.at_corner]));
    }

    void go_round(std::size_t i, bool is_new) {
        Person& p = people_[i];
        if (!p.asks && p.way.arrives && p.on.done(p.way) && !is_new) {
            p.at_corner = (p.at_corner + 1) % p.round.size();
            is_new = true;
        }
        if (is_new || (p.way.points.empty() && !p.asks)) {
            go(i, on_land(p.round[p.at_corner]));
        }
    }
    void go(std::size_t i, const Place& to) {
        people_[i].goal = to;
        ask(i);
    }
    // It goes on along its old way until the new one is there.
    void ask(std::size_t i) {
        people_[i].asks = true, people_[i].asked_ago = 0;
        ways_.ask(static_cast<std::uint32_t>(i));
    }

    static float pace_of(const Person& p) {
        if (p.caught > 0) {
            return 0;
        }
        constexpr std::array<float, 4> kGuard{1.3F, 0, 1.9F, 3.3F};
        constexpr std::array<float, 3> kThief{1.5F, 0, 3.6F};
        return p.guards ? kGuard[p.does.choice] : kThief[p.does.choice];
    }
    static void turn_by(Person& p, float angle) { p.ahead = unit(turned(turn_about({0, 1, 0}, angle), p.ahead)); }
    static void turn_to(Person& p, const Place& there) {
        const Vec3 to = there - p.walker.feet();
        turn_towards(p, {to.x, 0, to.z});
    }
    static void turn_towards(Person& p, Vec3 to) {
        if (length(to) > 0.1F) {
            const float angle = std::atan2(cross(p.ahead, to).y, dot(p.ahead, to));
            turn_by(p, std::clamp(angle, -5 * kSeconds, 5 * kSeconds));  // radians a second
        }
    }

    void walk() {
        passers_.clear();
        for (Person& p : people_) {
            const float pace = pace_of(p);
            const Vec3 wished = pace > 0 ? rigid::wish_along(p.way, p.on, p.walker, pace, kSeconds).velocity : Vec3{};
            const Vec3 now = p.walker.velocity();
            passers_.push_back({.at = p.walker.feet(), .velocity = {now.x, now.z}, .wished = {wished.x, wished.z}, .fastest = std::max(pace * 1.1F, 1.0F)});
        }
        keep_apart(passers_, {}, kSeconds, jobs_, speeds_);
        for (std::size_t i = 0; i < people_.size(); ++i) {
            Person& p = people_[i];
            p.before = p.walker.feet();
            p.walker.step(world_, {.velocity = {speeds_[i].x, 0, speeds_[i].z}}, kSeconds);
            const Vec3 now = p.walker.velocity();
            if (pace_of(p) > 0 && std::hypot(now.x, now.z) > 0.5F) {
                turn_towards(p, {now.x, 0, now.z});
            }
        }
    }

    static Colour colour_of(const Person& p) {
        constexpr std::array<Colour, 4> kGuard{Colour{70, 62, 96}, Colour{235, 205, 70}, Colour{245, 140, 45}, Colour{225, 55, 45}};
        constexpr std::array<Colour, 3> kThief{Colour{70, 130, 235}, Colour{120, 110, 220}, Colour{90, 210, 235}};
        return p.caught > 0 ? Colour{240, 240, 240} : p.guards ? kGuard[p.does.choice] : kThief[p.does.choice];
    }

    void draw_mind(Picture& picture, std::size_t i, const Place& feet) const {
        const Person& p = people_[i];
        const Colour colour = colour_of(p);
        const std::string& does = (p.guards ? guard_does_ : thief_does_).name(p.does.choice);
        const std::string words = p.caught > 0 ? "caught" : std::format("{} {:.0f}%", does, static_cast<double>(p.sure * 100));
        const Vec3 right = picture.camera.right * 0.075F, up = picture.camera.up * 0.075F;
        picture.lines.text(feet + (Vec3{0, 2.5F, 0} - right * (static_cast<float>(words.size()) * 3)), words, right, up, colour, true);
        constexpr Vec3 kUp{0, 0.12F, 0};
        if (pace_of(p) > 0) {
            Place from = feet;
            for (std::size_t k = p.on.next; k < p.way.points.size(); ++k) {
                picture.lines.line(from + kUp, p.way.points[k] + kUp, colour);
                from = p.way.points[k];
            }
        }
        if (!p.guards) {
            return;
        }
        Place before = feet + kUp;  // what it can see, as far as the walls let it
        constexpr int kRays = 16;
        for (int k = 0; k <= kRays; ++k) {
            const Vec3 way = turned(turn_about({0, 1, 0}, kWide * (2 * static_cast<float>(k) / kRays - 1)), p.ahead) * kFar;
            const auto met = world_.first_on(feet + Vec3{0, kEyes, 0}, way);
            const Vec3 to = way * (met ? met->part : 1.0F);
            const auto on = [](double at, float by) { return std::clamp(static_cast<float>(at) + by, -kHalf, kHalf); };
            const Place end = on_land({on(feet.x, to.x), on(feet.z, to.z)}) + kUp;
            picture.lines.line(before, end, colour);
            before = end;
        }
        picture.lines.line(before, feet + kUp, colour);
        if (!guard_senses_.of(i).empty()) {
            const Noticed& one = guard_senses_.of(i).front();
            picture.lines.line(feet + Vec3{0, kEyes, 0}, one.at, colour, true);
            picture.lines.cross(one.at, 0.35, colour, true);
        }
    }

    void block(Vec3 low, Vec3 high, Colour colour) {
        rigid::Setup s{.solid = {.half = (high - low) * 0.5F}, .where = {Place{} + (low + high) * 0.5F, {}}};
        s.density = 0;
        shown_.push_back({world_.add(s), s.solid, colour});
    }

    Jobs& jobs_;
    Painter& painter_;
    Bodies bodies_;
    rigid::World world_;
    rigid::WayQueue ways_{{.net = 0.4F, .farthest_fall = 0}};
    CheckeredLand land_{painter_, world_, kHalf, land};
    Choices guard_does_{kGuardText, kGuardKnows}, thief_does_{kThiefText, kThiefKnows};
    Senses guard_senses_, thief_senses_;
    std::vector<Shown> shown_;
    std::vector<Person> people_;
    std::size_t guards_ = 0;  // so many of them, they come first
    std::vector<Watcher> guards_eyes_, thieves_eyes_;
    std::vector<Visible> guards_seen_, thieves_seen_;
    std::vector<NoiseHeard> steps_heard_;
    std::vector<Passer> passers_;
    std::vector<Vec2> speeds_;
    bool shows_minds_ = true;
    int steps_ = 0, chases_ = 0, lost_ = 0, caught_ = 0;
};

const SceneEntry kEntry{"Guards", "Four guards on their rounds and two thieves. Over each head stands what it does and how sure it is; the fans show what a guard sees, the crosses the place it has in mind. What they do stands in a text.",
                        [](Host& host) { return std::make_unique<Guards>(host); }};

}  // namespace

}  // namespace lab
