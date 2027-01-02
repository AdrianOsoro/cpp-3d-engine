// Rigid bodies: things with weight that fall, tip over, slide, bounce and lie on each other. It knows nothing of blocks, of a store or
// of pictures: a game puts bodies in, calls step() at a steady beat, and reads where they are.
//
// How a step works, in the manner of "Soft Step" (Erin Catto, box2d.org, 2024):
//   1. Who could touch whom: the bodies' bounds, sorted along x.
//   2. Where they touch: touch.hpp, up to four points for each pair. On ground of triangles (ground.hpp) a pair can touch in several directions.
//   3. Speeds: each point asks for the push that stops its two bodies from going into each other, one after another, and again
//      ("sequential impulses"). It begins with the pushes of the step before ("warm starting"), or a tower would never come to rest.
//      The step is cut into four short ones, which steadies a tower more than four rounds in one step do.
//      Bodies that touch, directly or through others, are an island. Islands have nothing to do with each other, so threads share them
//      out, and within one the order is always the same.
//   4. What has been still for half a second falls asleep, together with all that it touches, and costs almost nothing.
//
// Places are doubles; everything that is reckoned counts from one of the two bodies. So a tower 300 km out stands as well as here.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/base/rotation.hpp"
#include "engine/rigid/shapes/ground.hpp"
#include "engine/rigid/shapes/hull.hpp"
#include "engine/rigid/shapes/touch.hpp"
#include "engine/rigid/world/box_row.hpp"
#include "engine/rigid/world/box_tree.hpp"
#include "engine/rigid/world/joint.hpp"
#include "engine/rigid/world/report.hpp"

namespace engine::rigid {

struct Setup {
    Solid solid{};
    Transform where{};
    Vec3 velocity{};           // metres a second
    Vec3 spin{};               // radians a second, about the axis it points along
    float density = 500;       // kg a cubic metre, as wood; 0: it never moves, like ground
    float friction = 0.6f;     // of two bodies that touch, the geometric mean counts
    float bounce = 0;          // 0 to 1; of two, the greater
    std::uint32_t layers = 1;  // which kinds of thing it is, one bit each, as the game likes: for who asks only for some of them
    float rolling = 0.05f;     // what slows a rolling ball: like friction, but far less. As a football on grass; steel on steel has 0.001
    bool sleeps = true;        // false: it never falls asleep, nor does what it touches or is joined to
    std::shared_ptr<const Ground> ground{};  // then it is this, not `solid`, and never moves, whatever its density. Many may share one
    std::shared_ptr<const Hull> hull{};      // then it is this, not `solid`, and `where` is that of the hull's own middle and axes, see Hull::lies()
    std::optional<OwnWeight> weight{};  // what it weighs, and then `density` does not count. Its place and its speed are still those of the middle of the solid
};

struct Rules {
    Vec3 gravity{0, -9.81f, 0};
    int parts = 4;             // each step is cut into so many; for what hangs together by joints into twice as many
    // For tests and measurements, not for games: nothing falls asleep, and the limits of report.hpp are lifted, whatever that costs. step() throws LimitHit
    // where one cannot be. The steps and their parts are as you ask for them, and the solver stays one of first order: finer steps come nearer to the truth.
    bool exact = false;
    bool sleep = true;         // what lies still sleeps, and costs nothing until something wakes it. World::report() says what that took away
    // How deep bodies may sink in, from what speed on they bounce and much else goes by the smaller one of the two that touch: each length times how thick that is,
    // in half metres from its middle to its nearest side, and each speed times the root of it. These are the ends of that: of a plate of 2 mm, and of what is 4 m thick.
    float finest = 0.002f, coarsest = 4;
};

struct Asking {  // whom a question to the world is about
    std::uint32_t layers = UINT32_MAX;  // only bodies that are in one of these
    BodyId but{};                       // and not this one, nor a limb of it
};

struct Met {
    BodyId body;
    float part = 1;  // of the way
    Place at;        // where they touch
    Vec3 out;        // the way that the body's surface faces there, of length 1
};

struct Meeting {  // of something that is no body itself, but asks what it would touch
    BodyId body;
    Vec3 away;        // from that body to the one who asks, length 1
    float gap = 0;    // below 0: that deep in each other
    Vec3 from_middle; // where: from the middle of the one who asks,
    Vec3 on_body;     // and from the body's
    Vec3 velocity;    // of the body there
};

struct Passing {  // a body that was near a place in the last step
    BodyId body;
    Solid solid;
    Transform where;  // now
    Vec3 moved;       // in that step
};

struct Standing {  // a body that is near a place now
    BodyId body;
    Solid solid;
    Transform where;
    const Ground* ground = nullptr;  // then it is this, for as long as the body is there
    float reach = 0;                 // from its middle to its farthest corner
    bool moves = false;              // it can
};

// What is not where it should be is moved there like a damped spring, not at one blow: a blow would throw the upper bodies of a tower into
// the air. (Catto, "Soft Constraints", GDC 2011.) `rate`: speed for each metre that is wrong; `share` of a push, less `slack` of what was pushed so far.
struct Soft {
    float rate = 0, share = 1, slack = 0;
};

class World {
public:
    struct Contact;
    explicit World(Rules rules = {}) : rules_(rules) {}

    // Throws std::invalid_argument if nothing can have the weight that it was given. If that lies off the middle it gives back a limb: Contact::a and b are whole() of it.
    BodyId add(const Setup& setup);
    bool remove(BodyId id);    // what lay on it wakes up, and its joints are gone. Not one limb alone: only the whole
    // Several solids that hold together for good, as one body: it moves only if each of them has weight. `velocity` is that of their common middle.
    // Each stays a body in the eyes of all who ask what is where, a limb; what is done to it is done to the whole.
    BodyId add_whole(std::span<const Setup> parts, Vec3 velocity = {}, Vec3 spin = {});
    BodyId body_of(std::uint32_t slot) const { return {slot, bodies_[slot].round}; }  // of a contact: the body that is there now
    BodyId whole(BodyId id) const;                     // to which it belongs; of any other body itself
    std::size_t limbs(BodyId whole) const { return bodies_[whole.slot].limbs.size(); }
    BodyId limb(BodyId whole, std::size_t i) const;    // in the order in which they were given
    bool alive(BodyId id) const { return id.slot < bodies_.size() && bodies_[id.slot].alive && bodies_[id.slot].round == id.round; }

    // Holds two bodies together as they are now. Throws std::invalid_argument if they are not two, or if neither can move.
    JointId connect(const JointSetup& setup);
    bool disconnect(JointId id);
    bool alive(JointId id) const { return id.slot < joints_.size() && joints_[id.slot].alive && joints_[id.slot].round == id.round; }  // it may have broken
    // These ask for a joint that is alive.
    float measure(JointId id) const { return joints_[id.slot].measure; }  // of a hinge: also beyond a full turn
    float pull(JointId id) const { return joints_[id.slot].pull; }        // newtons: all that it passed on in the last step, shared out evenly over it
    float turning(JointId id) const { return joints_[id.slot].turning; }  // newton metres, the same
    void set_motor(JointId id, Motor motor);                              // wakes both
    void set_spring(JointId id, Spring spring);

    // With `jobs` it is shared out over their threads. How many there are changes nothing: the result is the same to the last bit.
    void step(float seconds, Jobs* jobs = nullptr);

    // All of these ask for a body that is alive.
    const Transform& where(BodyId id) const { return bodies_[id.slot].where; }
    Vec3 velocity(BodyId id) const { return lead(id).velocity + cross(lead(id).spin, from_lead(id)); }
    Vec3 spin(BodyId id) const { return lead(id).spin; }
    float mass(BodyId id) const { return lead(id).per_kilo > 0 ? 1 / lead(id).per_kilo : 0; }  // of the whole
    float friction(BodyId id) const { return bodies_[id.slot].friction; }
    // What a push of 1 newton second at `from_middle` does at once to the speed of that point, in the direction of `push`, which has length 1.
    float gives(BodyId id, Vec3 from_middle, Vec3 push) const;
    // The spin that a turning of so many newton metre seconds gives it.
    Vec3 spun_by(BodyId id, Vec3 turning) const { return lead(id).loose * turning; }
    bool asleep(BodyId id) const { return lead(id).asleep; }
    Vec3 angular_momentum(BodyId id) const;
    // `push` in newton seconds, at a point `from_middle` of the body. Wakes it.
    void push(BodyId id, Vec3 push, Vec3 from_middle = {});
    void push_and_turn(BodyId id, Vec3 push, Vec3 turning);  // of many pushes: their sum, and that of each arm x push
    // The same for the weight of what rests on it: that lets it fall asleep, and on what sleeps it does nothing.
    void bear(BodyId id, Vec3 push, Vec3 from_middle);
    // A force and a turning (newtons, newton metres) that act evenly through the next step, as gravity does, and then no more; several add up.
    // `along`: kilos that the body has to drag with it and that weigh nothing, such as the water round a ball. What sleeps
    // wakes, unless it fell asleep under the same force, to 0.1 m/s2: so who adds the same one in every step lets it sleep, and need not ask. When such a
    // force ends it sleeps on, wherever that is: then wake() it.
    void carry(BodyId id, Vec3 force, Vec3 turning, float along = 0);
    // The same for who leaves sleepers alone, as a pool, a car and a net do: it wakes nobody, and carry() does not miss it there. But if something else wakes
    // the body before the next step is done, the force is there: a raft that is struck would else fall for one step as if there were no water.
    void carry_awake(BodyId id, Vec3 force, Vec3 turning, float along = 0);
    struct Carried {
        BodyId body;
        Vec3 force, turning;
    };
    void carry_awake(std::span<const Carried> what);  // of those that are still there: for who sleeps as well, and so does not reckon its forces anew
    void wake(BodyId id);
    struct Undo {
        BodyId body;
        float kept = 0;  // 0 to 1: how much of the last step counts
    };
    // For what was stopped by something that then broke: as if only a part of the last step had happened to it, and as much to all that it touches or is
    // joined to, and to all that touches that. Their speeds then lie between those they came with and those they have, all by the same part. So nobody
    // keeps an answer to a push that is gone, and together they have no more energy than at the beginning or at the end of the step.
    void undo(std::span<const Undo> what);
    // Two bodies that push each other through something that is no body, as a car does through its wheels what it drives over. In the next step they
    // belong together as if they touched: if one is awake the other wakes, and they fall asleep together.
    void lean(BodyId one, BodyId two);

    // The first body on a straight way: that of a line, or with a `radius` that of a ball. What it begins in it does not see.
    std::optional<Met> first_on(Place from, Vec3 way, float radius = 0, const Asking& asking = {}) const;

    // Adds all that `solid` would touch there, or comes nearer to than `reach`, in the order of the bodies.
    void meet(const Solid& solid, const Transform& where, float reach, std::vector<Meeting>& out, const Asking& asking = {}, Fine fine = {}) const;

    // Adds every body that can move and came nearer to `middle` than `reach` anywhere on its way in the last step, or a little farther, in the
    // order of the bodies.
    void passing(Place middle, float reach, std::vector<Passing>& out) const;

    // Adds every body, also one that never moves, of which something may be nearer to `middle` than `reach`, in the order of the bodies.
    void around(Place middle, float reach, std::vector<Standing>& out, const Asking& asking = {}) const;

    const Rules& rules() const { return rules_; }
    std::size_t bodies() const { return alive_; }
    std::size_t awake() const { return awake_.size(); }
    // How many bodies the last step had to slow, since they turned faster than it can follow: two whole rounds in each part of a
    // step, and a quarter of one for what has joints.
    std::size_t slowed() const { return report_.of(Limit::spin).last; }
    const Report& report() const { return report_; }  // that, and all else that did not go as it should
    // For what belongs to the world and is no body, such as walkers and cars. It counts for the step that comes next; an exact world throws at once.
    void tell(Limit limit, double value, BodyId body);

    struct Contact {
        std::uint32_t a = 0, b = 0;            // slots of the two bodies, of a whole the one that all its limbs have in common
        std::uint32_t limb_a = 0, limb_b = 0;  // and of the solids that touch, limb_a < limb_b. With ground there is one contact for each direction
        Vec3 away;
        int count = 0;
        float places = 0;                      // at which it should have been looked at on its way, if that were too many; see report.hpp
        bool full = false;                     // it has more corners than an outline holds
        struct Point {
            Vec3 on_a, on_b;         // from the middles of a and b
            Vec3 arm_a, arm_b;       // and where that is since the two have turned within the step
            float gap = 0;           // when the step began
            float push = 0, most_push = 0;
            Vec3 rub;                // the push of friction, across `away`
            Vec3 given;              // all that it pushed b, and b it, in the whole step
            std::uint32_t name = 0;
            float rest = 0, per_push = 0, per_rub = 0, coming = 0;
        };
        std::array<Point, 4> point;
        float friction = 0, bounce = 0, rolling = 0;  // rolling: metres, times the push = the turning it takes away
        Fine fine;
        Soft spring;
        float sinks = 0, most_out = 0, bounces_from = 0;  // metres that the two may lie in each other; metres a second with which they leave each other at most; and from which on they bounce
        float part = 0;                               // seconds in which each push acts: push / part is a force. Before the solver: in the last step
    };
    std::span<const Contact> contacts() const { return contacts_; }  // for debug lines and for sounds
    struct Hit {
        BodyId limb;
        Vec3 push, turning;  // newton seconds, and about its middle
    };
    std::span<const Hit> hits() const { return hits_; }  // what push() did to limbs of wholes between the last two steps

private:
    struct Load {
        Vec3 force, turning;
        float along = 0;
    };
    struct Body {
        Transform where;
        Vec3 velocity, spin;
        Vec3 came, came_spin;        // the same when the step began
        Vec3 moved;                  // since the step began
        Quat turned;                 // since the step began
        float per_kilo = 0;          // 1 / mass; 0 for what never moves
        Vec3 heavy;                  // inertia about its own three axes
        Mat3 loose;                  // 1 / inertia, as the world's axes see it
        Solid solid;
        std::shared_ptr<const Ground> ground;
        std::shared_ptr<const Hull> hull;  // at which `solid` looks
        float friction = 0, bounce = 0, rolling = 0, reach = 0;  // reach: from the middle to the farthest corner
        float size = 1;              // how thick it is in half metres from its middle to its nearest side, within Rules::finest and coarsest
        std::uint32_t layers = 1;
        float still = 0;             // seconds
        Transform rests{};           // where it was when that began, and then anew every half second;
        Transform halfway{};         // and a quarter of a second later
        float since = 0, half = 0;   // seconds from the first until now, and until the second
        Vec3 force, turning;         // see carry(): for this step,
        float along = 0;
        Vec3 lift, twist;            // and what they do to its speed and spin each second
        Vec3 rises;                  // that lift in the last step, if carry() did something to it then
        Load asked, bore;            // the part of it that came through carry(), for this step and in the last one that it was awake
        std::uint32_t round = 0, group = 0;  // group: who fell asleep together
        std::uint32_t family = UINT32_MAX;   // who hang together by joints, directly or through others: the lowest slot of them. None: UINT32_MAX
        std::uint32_t lead = 0;      // the slot that has its weight and its speed: its own, or of a limb that of the whole
        Local lies;                  // of a limb: how it lies in the whole
        std::vector<std::uint32_t> limbs;    // of a whole, which has no solid itself
        bool alive = false, asleep = false;
        float bears = 0;             // kilos that rest on it in this step, see find_loads()
        bool sleeps = true;          // as Setup has it
        bool pressed = false;        // carry() did something to it in this step
        float whirls = 0;            // radians a second with which it would have turned in this step, if that was too fast
    };
    struct Faster;  // world_parts.hpp
    struct Alone {  // what a body weighs without what it drags along
        std::uint32_t body;
        float per_kilo;
        Vec3 heavy;
    };
    struct Bound {
        double x0, x1, y0, y1, z0, z1;
        std::uint32_t body, lead;
        bool active;
    };

    // How the two of a joint lie at this moment.
    struct Pose {
        Vec3 ra, rb, apart, axis;    // from each middle to its point, from the one point to the other, and the free way
        Vec3 wrong;                  // by what turn they are off, as a vector
        float angle = 0;             // of a hinge, without whole turns
        Vec3 leans_about{};          // of a ball joint with a cone,
        float leans = 0;             // and by how much
        bool twists = true;          // whether it can be said how far it is twisted
    };
    // One way in which two bodies can move against each other. A push of 1 pushes `b` along it and turns each about its own.
    struct Way {
        Vec3 along, turns_a, turns_b;
        float per_speed = 0;         // the push that changes their speed along it by 1
    };
    struct Across {                  // the two ways across an axis, and how the bodies answer a push along them
        Vec3 one, two;
        float k11 = 0, k12 = 0, k22 = 0, under = 0;
        Vec3 answer(Vec3 wanted) const;  // the push that makes this speed
    };
    // All of a joint that stays as it is until its bodies turn again.
    struct Ready {
        Pose pose;
        Way free, leans;             // its free way, and that out of the cone
        Mat3 unturn, unpush;         // what turning makes this spin, and what push at the shared point this speed
        Across across;               // of a hinge instead of `unturn`, of a slider instead of `unpush`
    };
    struct Joint {
        JointKind kind = JointKind::ball;
        std::uint32_t a = 0, b = 0, round = 0;
        bool alive = false, touch = false;
        Vec3 on_a, on_b, axis;       // each as its own body sees it, the axis as `a` does
        Quat lies;                   // how `b` lay as seen from `a`
        float low = 0, high = 0, lean = 0, breaks = 0, breaks_turning = 0;
        Motor motor;
        Spring spring;
        float measure = 0, pull = 0, turning = 0;
        Vec3 passed, passed_turning;      // in this step so far, newton seconds and newton metre seconds
        Vec3 strains, strains_turning;    // what it bears, newtons and newton metres, blows smoothed over kBlow,
        float most = 0, most_turning = 0; // and the most of that in this step
        // The pushes so far in this step: they are kept for the next.
        Vec3 hold, twist;            // on the shared point, and against turning
        float below = 0, above = 0, drive = 0, swing = 0, leaned = 0;  // of the limits, the motor, the spring, and the cone
        float part = 0;              // seconds in which each of them acts
        Ready ready;
    };
    // What is the same for all that is solved in one part of a step.
    struct Going {
        float part = 0;              // seconds
        bool is_soft = false;        // whether what is wrong is put right as well, or only the speeds
        Soft joints;
    };

    struct Lifted { Vec3 by, goes, stands; float mass = 0; bool touches = false, judged = false; };  // newtons by which carry() lifts an island, its momentum, and newtons by which what never moves bears it
    // What keeps an island where it is. Without anything it flies, however slowly.
    enum class Held : std::uint8_t { by_nothing, by_joints, by_forces, by_contacts };
    struct Hitting {
        Limit limit;
        double value;
        BodyId body;
    };
    // Bodies, contacts and joints that one thread works on: one island, or several small ones.
    struct Batch {
        std::uint32_t body, body_end, contact, contact_end, joint, joint_end;  // in moving_, in order_ and in joint_order_
        std::vector<Hitting> hit{};
    };

    // What a contact was a step ago: nothing, one contact, or with ground several one after another.
    struct Last {
        const Contact* first = nullptr;
        std::uint32_t count = 0;
        bool sleeps = false;  // it stays as it was
    };

    const Body& lead(BodyId id) const { return bodies_[bodies_[id.slot].lead]; }
    Vec3 from_lead(BodyId id) const { return bodies_[id.slot].lead == id.slot ? Vec3{} : bodies_[id.slot].where.at - lead(id).where.at; }
    bool active(std::uint32_t slot) const { return bodies_[bodies_[slot].lead].per_kilo > 0 && !bodies_[bodies_[slot].lead].asleep; }
    std::uint32_t take_slot();
    void dress(Body& b, const Setup& s);
    void note(BodyId id, Vec3 push, Vec3 turning);
    void follow(const Body& whole);
    void shift(std::uint32_t slot, Vec3 by);
    enum class During { now, last_step };
    Box place_of(std::uint32_t slot, During time) const;  // the box round it, and with last_step also round where it was then
    template <typename Use>
    void each_solid(std::uint32_t slot, const Use& use) const {  // of a body itself, of a whole its limbs
        const std::vector<std::uint32_t>& limbs = bodies_[slot].limbs;
        if (limbs.empty()) {
            use(slot);
        }
        std::ranges::for_each(limbs, use);
    }
    void note_places();                        // of all who are awake, after a step
    std::span<const std::uint32_t> near(const Place& low, const Place& high, During time) const;  // slots in order; it holds until the same thread asks again
    static void remember(Contact& c, const Contact& was);
    Bound just_round(std::uint32_t slot) const;  // where it is now
    Bound bound_of(std::uint32_t slot, float seconds) const;
    void find_pairs(float seconds);
    void touch_grounds(float seconds, Jobs* jobs);
    void find_contacts(float seconds, Jobs* jobs);
    bool is(BodyId asked, std::uint32_t slot) const;
    bool is_asked(std::uint32_t slot, const Asking& asking) const;
    static bool carries(const Body& b);
    Vec3 pulled(const Body& limb) const;                     // what carry() does to its speed each second, without gravity's share
    float whirled(const Body& limb) const;                   // and by its turning to that of its farthest corner
    float hurries(const Body& b, float seconds) const;       // and both together until the end of the step, at most
    float look_ahead(const Body& a, const Body& b, float seconds) const;
    bool one_family(std::uint32_t a, std::uint32_t b) const { return bodies_[a].family == bodies_[b].family && bodies_[a].family != UINT32_MAX; }
    bool flies_past(const Body& a, const Body& b, const Touch& t, float seconds, float& places) const;
    void find_islands();
    void solve_batch(Batch& batch, float seconds);
    void look_back(Batch& batch) const;  // what of its bodies has to be told
    void sum_up();
    // Joints open less when a step is cut finer; that helps more than going over all of them more often, and costs the same.
    int parts_of(bool joined) const { return joined ? rules_.parts * 2 : rules_.parts; }
    void bounce(Contact& c);
    void wake_joined();
    static Going going(float part, bool is_soft);
    // What hangs on a joint counts as a metre thick: the numbers of the joints are for that, and contacts of another scale on the same bones tore them apart.
    float size_of(const Body& b) const { return bodies_[b.lead].family == UINT32_MAX ? b.size : 1; }
    Fine fine_of(const Body& a, const Body& b) const;
    Pose pose_of(Joint& j) const;
    void get_ready(Joint& j);
    static void measure_hinge(Joint& j);
    static Across pair_across(Vec3 axis, const Mat3& gives);
    void push_again(Joint& j);
    static void last_for(Joint& j, float part);
    static void add_up(Joint& j, float part);
    void solve_joint(Joint& j, const Going& going);
    void hold_together(Joint& j, const Going& going);
    void solve_free_way(Joint& j, const Going& going);
    void solve_ball(Joint& j, const Going& going);
    static Way way_of(const Body& a, const Body& b, Vec3 along, Vec3 turns_a, Vec3 turns_b);
    static float speed_along(const Body& a, const Body& b, const Way& way);
    static void push_along(Body& a, Body& b, const Way& way, float by);
    static void stop_at(Body& a, Body& b, const Way& way, float& pushed, float room, float side, const Going& going);
    void break_joints(float seconds);
    static float gapes(const Joint& j);
    void list_apart();
    static Vec3 arm(const Body& b, const Body& limb, Vec3 point);
    void find_arms(Contact& c) const;
    float begin(Contact& c, float part, float falls);  // returns the gap where it is least
    void push_again(Contact& c);
    void solve(Contact& c, const Going& going);
    void turn_on(Body& b, float part);
    void keep_off(std::uint32_t slot, const Body& wall, float least);
    void stop_at_walls();
    void find_loads();           // how many kilos rest on each, as far as it matters
    void take_up();              // what they carry in this step
    void put_down();
    void fall_asleep(float seconds);
    void find_holds(float seconds);
    bool lies_still(const Body& b, Held held) const;
    void wake_group(std::uint32_t slot);
    void wake_stirred();
    void wake_struck();
    void forget_stirred();
    void is_awake(std::uint32_t slot);
    void is_gone(std::uint32_t slot);
    void begin_step(Body& b);
    static void set_loose(Body& b);
    std::uint32_t island(std::uint32_t slot);
    static void change(Body& b, Vec3 push, Vec3 turning);

    Rules rules_;
    std::vector<Body> bodies_;
    // Where each body is that has a solid, and where it was in the last step, for all who ask.
    BoxTree still_;        // those that stand or sleep, and until the end of the step those that are new or have just woken up,
    BoxRow awake_places_;  // and those that are awake
    struct Sleeping {
        std::uint32_t group, slot;
    };
    std::vector<std::uint32_t> awake_;  // slots of all that can move and do not sleep, in order; of a whole only its own
    std::vector<Sleeping> sleeping_;    // and of those that do
    std::vector<std::uint32_t> stirred_;  // those that slept when carry() or carry_awake() was asked of them
    std::vector<std::uint32_t> free_, root_, moving_;
    std::vector<std::uint32_t> names_, rank_;  // of the islands that are awake: their lowest slots in order, and for such a slot which it is
    std::vector<Contact> contacts_, before_;
    std::vector<Bound> bounds_;                    // of the solids that are awake
    std::vector<std::uint64_t> pairs_;
    std::vector<std::uint8_t> restless_;
    std::vector<Held> held_;
    std::vector<Lifted> lifted_;
    std::vector<std::uint32_t> slid_;              // who went on along a wall in this step
    std::vector<Last> last_;                       // for each contact
    std::vector<std::size_t> on_ground_;           // those of pairs_ of which one is ground
    std::vector<std::vector<Touch>> on_ground_touches_;  // and where they touch
    std::vector<std::uint32_t> order_, place_;     // contacts, island by island; where the next one of an island goes
    std::vector<Batch> batches_;
    std::vector<std::array<BodyId, 2>> leaning_;  // for the next step
    std::vector<Hit> hits_, new_hits_;
    struct Resting {
        std::uint32_t above, below;  // below: UINT32_MAX for what never moves
    };
    struct Crowd {  // what the bodies of an island weigh
        float all = 0, least = 0;
    };
    std::vector<Crowd> crowds_;
    std::vector<Resting> resting_;
    std::vector<float> next_bears_, shares_;       // by body
    std::vector<Alone> alone_;                     // of those of moving_ that carry something
    std::vector<Joint> joints_;
    std::vector<std::uint32_t> free_joints_, joint_order_;
    std::vector<std::uint64_t> apart_;             // pairs that do not touch, since a joint holds them; in order
    float unsure_ = 0;  // metres by which what carries gives in steps of this length: who tells a face from an edge more finely than that sees them change for ever
    std::size_t alive_ = 0;
    Report report_;
    std::vector<Hitting> told_;                    // since the last step, and in this one by those who work alone
    std::uint32_t next_group_ = 1;
};

}  // namespace engine::rigid
