#include "engine/sound/voices.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#ifdef __SSE2__
#include <immintrin.h>
#endif

namespace engine {

namespace {

constexpr float kSpeedOfSound = 343;  // metres a second
constexpr float kOpen = 20'000;       // hertz: what passes when nothing is in the way
constexpr std::size_t kQuick = 64;    // numbers, 1.3 ms: so soon a sound is there. More would take the edge off a knock

// Filters that die away end in numbers so small that some processors take a hundred times as long for them. In this thread they are 0.
class NoTinyNumbers {
public:
#ifdef __SSE2__
    NoTinyNumbers() : before_(_mm_getcsr()) { _mm_setcsr(before_ | 0x8040U); }
    ~NoTinyNumbers() { _mm_setcsr(before_); }

private:
    unsigned before_;
#else
    NoTinyNumbers() {}
#endif
};

// Of a low-pass, how far it goes to each new number.
float open_at(float hertz) { return hertz >= kOpen * 0.95F ? 1 : 1 - std::exp(-2 * std::numbers::pi_v<float> * hertz / kSoundRate); }

// A curve through four numbers, `t` of the way from the second to the third. Straight lines would sound dull and rough.
inline float between(const float* four, float t) {
    const float a = four[0], b = four[1], c = four[2], d = four[3];
    return b + 0.5F * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

}  // namespace

Voices::Voices() : voices_(kMostPlaying) {
    loud_.reserve(kMostPlaying);
    bus_is_.fill(1), bus_wants_.fill(1);
}

void Voices::obey(const Order& order) {
    using enum Order::What;
    switch (order.what) {
        case ears: ears_ = order.at, ears_velocity_ = order.velocity, ears_right_ = order.right, ears_ahead_ = order.ahead; return;
        case room: room_ = order.room; return;
        case bus: bus_wants_[order.bus] = order.value; return;
        case begin: {
            Voice& voice = voices_[order.who.slot];
            voice = {.who = order.who, .play = order.play, .sound = order.sound, .stream = order.stream, .plays = true};
            if (order.play.fades_in > 0) {
                voice.fade = 0, voice.fades = 1 / (order.play.fades_in * kSoundRate);
            }
            return;
        }
        default: break;
    }
    Voice& voice = voices_[order.who.slot];
    if (!voice.plays || voice.who != order.who) {
        return;  // it has ended meanwhile
    }
    switch (order.what) {
        case stop: voice.stops = true, voice.fades = -voice.fade / std::max(order.value * kSoundRate, static_cast<float>(kBlock)); break;
        case volume: voice.play.volume = order.value; break;
        case pitch: voice.play.pitch = order.value; break;
        case hide: voice.play.hidden = order.value; break;
        case move: voice.play.at = order.at, voice.play.velocity = order.velocity; break;
        default: break;
    }
}

// How loud it has to be in each ear, and how high and how dull.
void Voices::aim(Voice& voice) const {
    const Play& play = voice.play;
    const float loud = play.volume * std::clamp(voice.fade, 0.0F, 1.0F);
    const float bus = bus_wants_[static_cast<std::size_t>(play.bus)];
    voice.step = play.pitch;
    if (!play.at) {
        voice.want_left = voice.want_right = loud, voice.want_echo = 0, voice.want_open = 1;
        voice.counts = loud * bus * play.important;
        return;
    }
    const Vec3 to = *play.at - ears_;
    const float far = length(to);
    const Vec3 way = far > 1e-4F ? to * (1 / far) : Vec3{};
    // As 1 / distance, as in the open; and towards the end faster, so that it is really silent there.
    const float left_over = std::clamp((play.far - far) / (play.far - play.near), 0.0F, 1.0F);
    const float reaches = play.near / std::max(far, play.near) * std::min(1.0F, 3 * left_over);
    const float beside = std::clamp(dot(way, ears_right_), -1.0F, 1.0F) * std::min(1.0F, far / 0.5F), ahead = dot(way, ears_ahead_);
    const float turn = (beside + 1) * std::numbers::pi_v<float> / 4;  // the squares of both together stay the same
    const float through = 1 - 0.75F * play.hidden;
    voice.want_left = loud * reaches * through * std::cos(turn), voice.want_right = loud * reaches * through * std::sin(turn);
    // The echo comes from all sides and hardly cares how far it was.
    voice.want_echo = room_.seconds > 0 ? loud * std::sqrt(reaches) * std::min(1.0F, 3 * left_over) * 0.5F * through : 0;
    const float hertz = kOpen * std::pow(0.035F, play.hidden) / (1 + far / 120) * (ahead < 0 ? 1 + 0.55F * ahead : 1);  // the ears point forward
    voice.want_open = open_at(hertz);
    const float comes = std::clamp((kSpeedOfSound + dot(ears_velocity_, way)) / std::max(kSpeedOfSound + dot(play.velocity, way), 1.0F), 0.5F, 2.0F);
    voice.step *= comes;
    voice.counts = loud * reaches * through * bus * play.important;
}

std::size_t Voices::from_the_disk(Voice& voice, std::size_t many) {
    const std::uint64_t before = voice.stream->starved();
    const std::size_t got = voice.stream->take(std::span(from_disk_).first(many));
    starved.fetch_add(voice.stream->starved() - before, std::memory_order_relaxed);
    voice.over = voice.stream->over();
    return got;
}

// Fills left_ with the next numbers of its sound, and right_ too if it has two tracks; returns how many there were before its end.
std::size_t Voices::read(Voice& voice, std::size_t many) {
    if (voice.stream != nullptr) {
        const std::size_t got = from_the_disk(voice, many);
        for (std::size_t i = 0; i < many; ++i) {
            left_[i] = i < got ? from_disk_[i][0] : 0, right_[i] = i < got ? from_disk_[i][1] : 0;
        }
        return many;
    }
    const std::vector<float>&left = voice.sound->left, &right = voice.sound->right;
    const auto size = static_cast<std::ptrdiff_t>(left.size());
    const auto step = static_cast<double>(voice.step), length = static_cast<double>(size);
    for (std::size_t i = 0; i < many;) {
        if (voice.at >= length) {
            if (!voice.play.loops) {
                voice.over = true;
                return i;
            }
            voice.at = std::fmod(voice.at, length);
        }
        const auto whole = static_cast<std::ptrdiff_t>(voice.at);
        // As long as all four neighbours are there, nobody has to look where the sound ends.
        const double until_end = whole >= 1 ? (length - 3 - voice.at) / step : 0;
        const std::size_t free = until_end >= 1 ? std::min(many - i, static_cast<std::size_t>(until_end)) : 0;
        for (std::size_t k = 0; k < free; ++k) {
            const double at = voice.at + static_cast<double>(k) * step;
            const auto place = static_cast<std::ptrdiff_t>(at);
            const auto t = static_cast<float>(at - static_cast<double>(place));
            left_[i + k] = between(left.data() + place - 1, t);
            if (!right.empty()) {
                right_[i + k] = between(right.data() + place - 1, t);
            }
        }
        if (free > 0) {
            voice.at += static_cast<double>(free) * step, i += free;
            continue;
        }
        const auto t = static_cast<float>(voice.at - static_cast<double>(whole));
        const auto near_the_end = [&](const std::vector<float>& track) {
            std::array<float, 4> four{};
            for (std::ptrdiff_t k = 0; k < 4; ++k) {
                const std::ptrdiff_t place = whole + k - 1;
                const bool inside = place >= 0 && place < size;
                four[static_cast<std::size_t>(k)] = inside || voice.play.loops ? track[static_cast<std::size_t>((place + size) % size)] : 0;
            }
            return between(four.data(), t);
        };
        left_[i] = near_the_end(left);
        if (!right.empty()) {
            right_[i] = near_the_end(right);
        }
        voice.at += step, ++i;
    }
    return many;
}

void Voices::mix(Voice& voice, std::size_t many) {
    const std::size_t got = read(voice, many);
    const bool two = voice.stream != nullptr || !voice.sound->right.empty();
    if (two && voice.play.at) {  // at a place in the world there is only one sound
        for (std::size_t i = 0; i < got; ++i) {
            left_[i] = (left_[i] + right_[i]) * 0.5F;
        }
    }
    const bool both = two && !voice.play.at;
    const std::size_t ramp = voice.began ? many : std::min(kQuick, many);
    if (!voice.began) {
        voice.open = voice.want_open;
    }
    // How far each number is on the way from what was to what is wanted.
    for (std::size_t i = 0; i < got; ++i) {
        way_[i] = std::min(1.0F, static_cast<float>(i + 1) / static_cast<float>(ramp));
    }
    if (voice.open < 1 || voice.want_open < 1) {
        const auto dull = [&](Track& track, float& past) {
            for (std::size_t i = 0; i < got; ++i) {
                track[i] = past += (track[i] - past) * (voice.open + (voice.want_open - voice.open) * way_[i]);
            }
        };
        dull(left_, voice.past[0]);
        if (both) {
            dull(right_, voice.past[1]);
        }
    } else if (got > 0) {
        voice.past = {left_[got - 1], right_[got - 1]};
    }
    const auto add = [&](Track& to, const Track& from, float was, float wanted) {
        for (std::size_t i = 0; i < got; ++i) {
            to[i] += from[i] * (was + (wanted - was) * way_[i]);
        }
    };
    auto& [bus_left, bus_right] = buses_[static_cast<std::size_t>(voice.play.bus)];
    add(bus_left, left_, voice.left, voice.want_left);
    add(bus_right, both ? right_ : left_, voice.right, voice.want_right);
    if (voice.echo > 0 || voice.want_echo > 0) {
        add(to_echo_, left_, voice.echo, voice.want_echo);
    }
    voice.left = voice.want_left, voice.right = voice.want_right, voice.echo = voice.want_echo, voice.open = voice.want_open;
    voice.began = true;
}

// Nobody hears it, and it goes on all the same: when its turn comes it is where it would be.
void Voices::go_on_silently(Voice& voice, std::size_t many) {
    if (voice.stream != nullptr) {
        from_the_disk(voice, many);
        return;
    }
    const auto length = static_cast<double>(voice.sound->left.size());
    voice.at += static_cast<double>(voice.step) * static_cast<double>(many);
    if (voice.at >= length) {
        voice.over = !voice.play.loops;
        voice.at = std::fmod(voice.at, length);
    }
    voice.began = true;
}

void Voices::fill(std::span<float> out) {
    const NoTinyNumbers none;
    for (Order order; orders.pop(order);) {
        obey(order);
    }
    for (std::size_t from = 0; from + 1 < out.size(); from += 2 * kBlock) {
        block(out.subspan(from, std::min(2 * kBlock, out.size() - from)));
    }
}

void Voices::block(std::span<float> out) {
    const std::size_t many = out.size() / 2;
    for (auto& bus : buses_) {
        bus[0].fill(0), bus[1].fill(0);
    }
    to_echo_.fill(0);
    loud_.clear();
    std::uint32_t playing = 0;
    for (std::uint32_t i = 0; i < voices_.size(); ++i) {
        Voice& voice = voices_[i];
        if (!voice.plays) {
            continue;
        }
        ++playing;
        voice.fade = std::clamp(voice.fade + voice.fades * static_cast<float>(many), 0.0F, 1.0F);
        aim(voice);
        if (voice.counts > 1e-5F) {
            loud_.push_back(i);
        }
    }
    if (loud_.size() > kMostHeard) {
        std::ranges::nth_element(loud_, loud_.begin() + kMostHeard, [&](std::uint32_t a, std::uint32_t b) { return voices_[a].counts != voices_[b].counts ? voices_[a].counts > voices_[b].counts : a < b; });
        for (std::size_t i = kMostHeard; i < loud_.size(); ++i) {
            voices_[loud_[i]].want_left = voices_[loud_[i]].want_right = voices_[loud_[i]].want_echo = 0;
        }
    }
    std::uint32_t mixed = 0;
    for (Voice& voice : voices_) {
        if (!voice.plays) {
            continue;
        }
        // Those whose turn is over are mixed once more, down to nothing.
        if (voice.want_left > 0 || voice.want_right > 0 || voice.want_echo > 0 || voice.left > 0 || voice.right > 0 || voice.echo > 0) {
            mix(voice, many), ++mixed;
        } else {
            go_on_silently(voice, many);
        }
        if (voice.over || (voice.stops && voice.fade <= 0)) {
            voice.plays = false;
            ended.push(voice.who);
        }
    }
    heard.store(mixed, std::memory_order_relaxed), silent.store(playing - mixed, std::memory_order_relaxed);
    auto& effects = buses_[static_cast<std::size_t>(Bus::effects)];
    echo_.add(room_, std::span(to_echo_).first(many), std::span(effects[0]).first(many), std::span(effects[1]).first(many));
    finish(out, many);
}

// The buses together, and never louder than a loudspeaker can be: then all is turned down at once and comes back within seconds, instead of being cut off
// with a crackle.
void Voices::finish(std::span<float> out, std::size_t many) {
    left_.fill(0), right_.fill(0);
    for (std::size_t bus = 0; bus < kBuses; ++bus) {
        const float goes = (bus_wants_[bus] - bus_is_[bus]) / static_cast<float>(many);
        for (std::size_t i = 0; i < many; ++i) {
            bus_is_[bus] += goes;
            left_[i] += buses_[bus][0][i] * bus_is_[bus], right_[i] += buses_[bus][1][i] * bus_is_[bus];
        }
        bus_is_[bus] = bus_wants_[bus];
    }
    constexpr float kMost = 0.98F, kComesBack = 1 + 1.0F / (0.5F * kSoundRate);
    float& all = bus_is_[kBuses];
    const float goes = (bus_wants_[kBuses] - all) / static_cast<float>(many);
    float loud = 0;
    for (std::size_t i = 0; i < many; ++i) {
        all += goes;
        const float left = left_[i] * all, right = right_[i] * all, most = std::max(std::abs(left), std::abs(right));
        held_ = std::min({1.0F, held_ * kComesBack, kMost / std::max(most, kMost)});
        out[2 * i] = left * held_, out[2 * i + 1] = right * held_;
        loud = std::max(loud, most * held_);
    }
    all = bus_wants_[kBuses];
    loudest.store(loud, std::memory_order_relaxed);
}

}  // namespace engine
