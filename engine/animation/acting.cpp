#include "engine/animation/acting.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

#include "engine/animation/blend.hpp"
#include "engine/base/must.hpp"

namespace engine {

namespace {

float eased(float part) { return part * part * (3 - 2 * part); }  // begins and ends softly

}  // namespace

void must_fit(const Role& role) {
    if (role.skeleton == nullptr || role.layers.empty()) {
        throw std::invalid_argument("a role needs a skeleton and at least one layer");
    }
    must_fit(*role.skeleton);
    const std::size_t bones = role.skeleton->bones.size();
    for (std::size_t l = 0; l < role.layers.size(); ++l) {
        const ActingLayer& layer = role.layers[l];
        const auto refuse = [&](const std::string& what) { throw std::invalid_argument(std::format("layer {} of a role: {}", l, what)); };
        if (layer.states.empty() || (!layer.mask.empty() && layer.mask.size() != bones)) {
            refuse("it has no states, or its mask does not fit the skeleton");
        }
        for (const State& state : layer.states) {
            if (state.clips.size() > 1 && state.input >= role.inputs.size()) {
                refuse(std::format("the state '{}' chooses by an input that is not there", state.name));
            }
            if (!(state.speed > 0) || !std::isfinite(state.speed)) {
                refuse(std::format("the state '{}' does not go forward", state.name));
            }
            if (state.paced && (state.input >= role.inputs.size() || state.clips.empty() || state.clips.front().at < 0)) {
                refuse(std::format("the state '{}' is paced and has no speeds to go by", state.name));
            }
            for (std::size_t i = 0; i < state.clips.size(); ++i) {
                if (state.clips[i].clip == nullptr || state.clips[i].clip->bones() != bones) {
                    refuse(std::format("a clip of the state '{}' does not fit the skeleton", state.name));
                }
                if (i > 0 && !(state.clips[i].at > state.clips[i - 1].at)) {
                    refuse(std::format("the clips of the state '{}' do not rise", state.name));
                }
            }
        }
        for (const Transition& transition : layer.transitions) {
            if ((transition.from != kAnyState && transition.from >= layer.states.size()) || transition.to >= layer.states.size() || !(transition.seconds >= 0) || transition.when.empty()) {
                refuse("a transition leads from or to a state that is not there, takes no time that there is, or asks for nothing");
            }
            for (const Asked& asked : transition.when) {
                if (asked.is != Is::over && asked.input >= role.inputs.size()) {
                    refuse("a transition asks for an input that is not there");
                }
            }
        }
    }
}

int every_so_many(float metres, float close) {
    return metres <= close ? 1 : metres <= 2 * close ? 2 : metres <= 4 * close ? 4 : 8;
}

Acting::Acting(const Role& role, std::uint32_t number) : role_(&role), inputs_(role.inputs.size(), 0), told_(role.inputs.size(), 0), steps_(number) {
    must_fit(role);
    rest_ = role.skeleton->rest(), scratch_ = rest_, shown_ = rest_;
    layers_.resize(role.layers.size());
    for (Layer& layer : layers_) {
        layer.stance = rest_, layer.from = rest_;
    }
    std::vector<Heard> nobody;
    reckon(0, nobody);
    shown_ = after_, before_ = after_;
}

void Acting::set(std::uint32_t input, float value) {
    ENGINE_MUST(input < inputs_.size());
    inputs_[input] = value;
}
void Acting::tell(std::uint32_t input) {
    ENGINE_MUST(input < told_.size());
    told_[input] = 1;
}

std::size_t Acting::bytes() const {
    const std::size_t stances = 5 + 2 * layers_.size();
    return sizeof *this + stances * rest_.size() * sizeof(BonePose) + layers_.size() * sizeof(Layer) + inputs_.size() * (sizeof(float) + 1);
}

Acting::Mix Acting::mix(const State& state) const {
    if (state.clips.empty()) {
        return {};
    }
    std::size_t second = 0;
    const float value = state.clips.size() > 1 || state.paced ? inputs_[state.input] : 0;
    while (second < state.clips.size() && state.clips[second].at <= value) {
        ++second;
    }
    if (second == 0 || second == state.clips.size()) {  // below the first, or above the last
        const Clip* const only = state.clips[second == 0 ? 0 : second - 1].clip;
        const float fits = second > 0 ? state.clips[second - 1].at : 0;
        const float hurry = state.paced && fits > 0 ? value / fits : 1;
        return {only, only, 0, only->seconds() / (state.speed * hurry)};
    }
    const Played &a = state.clips[second - 1], &b = state.clips[second];
    const float part = (value - a.at) / (b.at - a.at);
    // Metres in a round, if `at` is a speed; and so many at this speed take so long.
    const float stride = a.at * a.clip->seconds() * (1 - part) + b.at * b.clip->seconds() * part;
    const float seconds = state.paced && value > 0 && stride > 0 ? stride / value : a.clip->seconds() + (b.clip->seconds() - a.clip->seconds()) * part;
    return {a.clip, b.clip, part, seconds / state.speed, part > 0.5F || (state.paced && a.at == 0 && value > 0)};
}

float Acting::play(const State& state, float phase, std::span<BonePose> out) {
    const Mix mixed = mix(state);
    if (mixed.one == nullptr) {
        return 0;
    }
    mixed.one->sample(phase * mixed.one->seconds(), out);
    if (mixed.second > 0) {
        mixed.two->sample(phase * mixed.two->seconds(), scratch_);
        blend(scratch_, mixed.second, {}, out);
    }
    return 1;
}

void Acting::go_on(const State& state, Playing& playing, float seconds, std::uint32_t layer, std::vector<Heard>* heard) const {
    const Mix mixed = mix(state);
    if (mixed.one == nullptr) {
        return;
    }
    const float from = playing.phase, to = from + seconds / mixed.seconds;
    const bool ends = !state.loops && to >= 1;
    if (heard != nullptr && !playing.ended) {
        const Clip& counts = mixed.second_heard ? *mixed.two : *mixed.one;
        // A mark is heard when it lies at or after `from` and before `to`, so each one once, however the steps fall. The last moment of what does not go round counts too.
        for (float round = 0; round < (state.loops ? to : 1.0F); ++round) {
            for (const Mark& mark : counts.marks()) {
                const float at = round + mark.at / counts.seconds();
                if (at >= from && (at < to || ends)) {
                    heard->push_back({mark.what, layer});
                }
            }
        }
    }
    playing.phase = state.loops ? to - std::floor(to) : std::min(to, 1.0F);
    playing.ended = ends || playing.ended;
}

void Acting::choose_transition(const ActingLayer& plan, Layer& layer) {
    const State& state = plan.states[layer.now.state];
    const auto is_so = [&](const Transition& transition, const Asked& asked) {
        switch (asked.is) {
            case Is::above: return inputs_[asked.input] > asked.value;
            case Is::below: return inputs_[asked.input] < asked.value;
            case Is::told: return told_[asked.input] != 0;
            case Is::over: return state.clips.empty() || (!state.loops && (1 - layer.now.phase) * mix(state).seconds <= transition.seconds);
        }
        return false;
    };
    for (const Transition& transition : plan.transitions) {
        if ((transition.from == kAnyState ? transition.to == layer.now.state : transition.from != layer.now.state) || !std::ranges::all_of(transition.when, [&](const Asked& asked) { return is_so(transition, asked); })) {
            continue;
        }
        // Whoever changes his mind on the way goes on from where he is. The stance shown last is that; one state more to keep alive for each change is not needed.
        if (layer.faded < 1) {
            std::ranges::copy(layer.stance, layer.from.begin());
            layer.frozen = true, layer.frozen_amount = layer.amount;
        } else {
            layer.frozen = false;
        }
        layer.before = layer.now, layer.now = {.state = transition.to};
        layer.faded = transition.seconds > 0 ? 0.0F : 1.0F, layer.fades_in = transition.seconds;
        return;
    }
}

void Acting::reckon(float seconds, std::vector<Heard>& heard) {
    after_ = rest_;
    for (std::size_t l = 0; l < layers_.size(); ++l) {
        const ActingLayer& plan = role_->layers[l];
        Layer& layer = layers_[l];
        choose_transition(plan, layer);
        go_on(plan.states[layer.now.state], layer.now, seconds, static_cast<std::uint32_t>(l), &heard);
        float amount = 0;
        if (layer.faded < 1) {
            layer.faded = std::min(layer.faded + seconds / layer.fades_in, 1.0F);
        }
        if (layer.faded < 1) {
            if (!layer.frozen) {
                go_on(plan.states[layer.before.state], layer.before, seconds, static_cast<std::uint32_t>(l), nullptr);
                layer.frozen_amount = play(plan.states[layer.before.state], layer.before.phase, layer.from);
            }
            const float part = eased(layer.faded), old_amount = layer.frozen_amount * (1 - part);
            const float new_amount = play(plan.states[layer.now.state], layer.now.phase, layer.stance) * part;
            amount = old_amount + new_amount;
            if (amount > 0) {
                blend(layer.from, old_amount / amount, {}, layer.stance);
            }
        } else {
            amount = play(plan.states[layer.now.state], layer.now.phase, layer.stance);
        }
        layer.amount = amount;
        if (amount > 0) {
            if (plan.adds) {
                difference(rest_, layer.stance, scratch_);
                add(scratch_, amount, plan.mask, after_);
            } else {
                blend(layer.stance, amount, plan.mask, after_);
            }
        }
    }
    std::ranges::fill(told_, 0);
}

void Acting::step(float seconds, std::vector<Heard>& heard, int every) {
    every = std::max(every, 1);
    owed_ += seconds, ++waited_, ++steps_;
    if (steps_ % static_cast<std::uint32_t>(every) == 0) {
        std::swap(before_, shown_);  // from how it looks now, also if it was reckoned more or less often until now
        reckon(owed_, heard);
        owed_ = 0, waited_ = 0, goes_in_ = std::max(every, goes_in_ / 2);  // who comes nearer has something to catch up on: not all of it at once
    }
    if (waited_ + 1 >= goes_in_) {
        std::ranges::copy(after_, shown_.begin());
        return;
    }
    const float part = static_cast<float>(waited_ + 1) / static_cast<float>(goes_in_);
    for (std::size_t i = 0; i < shown_.size(); ++i) {
        shown_[i] = mixed(before_[i], after_[i], part);
    }
}

}  // namespace engine
