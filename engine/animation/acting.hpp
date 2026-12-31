// What a character does now, and what it does next: states, each with a movement, and transitions that lead from one to another when something is so. A game says
// once what there is (Role); each character has an Acting of its own, gets told how fast it goes and what happens to it, and gives back a stance.
//
//   Role role{.skeleton = &skeleton, .inputs = {"speed", "jump"}};
//   role.layers = {{.states = {{.name = "goes", .clips = {{&idle, 0}, {&walk, 1.4F}, {&run, 4}}, .input = 0}, {.name = "jumps", .clips = {{&jump}}, .loops = false}},
//                   .transitions = {{.from = 0, .to = 1, .seconds = 0.1F, .when = {{1, Is::told}}}, {.from = 1, .to = 0, .when = {{0, Is::over}}}}}};
//   Acting acting(role);
//   acting.set(0, speed), acting.tell(1), acting.step(seconds, heard);   // heard: feet that touched the ground, see Mark
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "engine/animation/clip.hpp"
#include "engine/animation/skeleton.hpp"

namespace engine {

struct Played {
    const Clip* clip = nullptr;
    float at = 0;  // the value of the state's input at which it is played alone
};
struct State {
    std::string name;
    // None: the layer does nothing, and what lies below shows. Several, by rising `at`: between two values both are mixed. All go round in the time of one,
    // so that the left foot of the walk meets the left foot of the run.
    std::vector<Played> clips;
    std::uint32_t input = 0;  // chooses between several
    bool loops = true;        // otherwise it stops at its end
    float speed = 1;
    // The input is how fast one goes, and `at` how fast the ground goes by under each clip. Then a round takes as long as the mixed stride needs at that
    // speed, and faster than the last clip its feet hurry: no foot slides. One that stands (at 0) has no say in it.
    bool paced = false;
};
enum class Is : std::uint8_t {
    above, below,  // the input compared with `value`
    told,          // somebody has called tell() since the last step
    over           // the state ends within the time that the transition takes, or has ended. It has no input, and never holds for one that loops
};
struct Asked {
    std::uint32_t input = 0;
    Is is = Is::told;
    float value = 0;
};
inline constexpr std::uint32_t kAnyState = 0xffffffff;
struct Transition {
    std::uint32_t from = kAnyState, to = 0;  // from any: but not from `to` itself
    float seconds = 0.2F;                    // in which one fades into the other
    std::vector<Asked> when;                 // all of them. The first transition for which that is so is taken
};
struct ActingLayer {
    std::vector<State> states;  // it begins with the first
    std::vector<Transition> transitions;
    std::vector<float> mask;    // see mask_from(); empty: all bones
    bool adds = false;          // its clips are put on top of what is below; what counts is how they differ from the skeleton at rest
};
struct Role {
    const Skeleton* skeleton = nullptr;  // it and all clips have to outlive the role
    std::vector<std::string> inputs;
    std::vector<ActingLayer> layers;  // each on top of those before
};
// Throws std::invalid_argument, saying where, if something is named that is not there, or a clip does not fit the skeleton.
void must_fit(const Role& role);

struct Heard {
    std::uint32_t what;  // of the Mark
    std::uint32_t layer;
};

// How often to reckon somebody anew who is so many metres away: every step, every second, fourth or eighth one. `close`: up to where every step counts.
int every_so_many(float metres, float close = 12);

class Acting {
public:
    // `role` has to outlive it. `number`: different ones make those who are reckoned rarely take turns, instead of all at once.
    explicit Acting(const Role& role, std::uint32_t number = 0);

    void set(std::uint32_t input, float value);
    void tell(std::uint32_t input);
    // `every`: only each so-manieth step is reckoned, for as much time at once, and what is shown goes there evenly in the steps after. Marks that are passed
    // are added to `heard`: of a mixture those of the clip that counts most (whoever is paced and hardly moves is heard as they walk, not as they stand), and while one state fades into another those of the new one.
    void step(float seconds, std::vector<Heard>& heard, int every = 1);

    std::span<const BonePose> stance() const { return shown_; }  // each bone from its parent, until the next step
    std::uint32_t state(std::size_t layer = 0) const { return layers_[layer].now.state; }
    float fading(std::size_t layer = 0) const { return layers_[layer].faded; }  // 1: the last change is done
    std::size_t bytes() const;

private:
    struct Playing {
        std::uint32_t state = 0;
        float phase = 0;  // 0 at its beginning, 1 at its end
        bool ended = false;
    };
    struct Layer {
        Playing now, before;
        float faded = 1, fades_in = 0;  // how far, and in how many seconds
        bool frozen = false;            // it changed again while it still faded: then it goes on from how it stood, and not from a state
        float amount = 0, frozen_amount = 0;
        std::vector<BonePose> stance, from;
    };
    struct Mix {  // which two clips count, and how much the second
        const Clip *one = nullptr, *two = nullptr;
        float second = 0;
        float seconds = 1;  // once round
        bool second_heard = false;
    };
    Mix mix(const State& state) const;
    float play(const State& state, float phase, std::span<BonePose> out);  // returns how much there is: 0 if the state has no clip
    void go_on(const State& state, Playing& playing, float seconds, std::uint32_t layer, std::vector<Heard>* heard) const;
    void choose_transition(const ActingLayer& plan, Layer& layer);
    void reckon(float seconds, std::vector<Heard>& heard);

    const Role* role_;
    std::vector<float> inputs_;
    std::vector<char> told_;
    std::vector<Layer> layers_;
    std::vector<BonePose> rest_, scratch_, before_, after_, shown_;
    float owed_ = 0;  // seconds that have passed and are not reckoned yet
    std::uint32_t steps_ = 0;  // counted from its number, so that not all are reckoned in the same one
    int waited_ = 0, goes_in_ = 1;  // steps since it was reckoned, and in how many it is shown to go there
};

}  // namespace engine
