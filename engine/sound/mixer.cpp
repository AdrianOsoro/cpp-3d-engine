#include "engine/sound/mixer.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "engine/base/must.hpp"
#include "engine/sound/voices.hpp"

namespace engine {

struct Mixer::Out : Order {};

namespace {

// A number that is none would stay in every filter for ever: nobody would hear anything any more.
float sane(float value, float low, float high) { return std::isfinite(value) ? std::clamp(value, low, high) : low; }
bool sane(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool sane(Place p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
constexpr float kLoudest = 8, kLowest = 1.0F / 16, kHighest = 8;

}  // namespace

Mixer::Mixer() : slots_(kMostPlaying), voices_(std::make_unique<Voices>()) {
    free_.reserve(kMostPlaying);
    for (std::uint32_t i = kMostPlaying; i > 0; --i) {
        free_.push_back(i - 1);
    }
}
Mixer::~Mixer() = default;

SoundHandle Mixer::keep(Sound sound) {
    must_fit(sound);
    return sounds_.add({.sound = std::make_unique<const Sound>(std::move(sound))});
}

void Mixer::forget(SoundHandle handle) {
    Kept* const kept = sounds_.find(handle);
    if (kept == nullptr || kept->forgotten) {
        return;
    }
    if (kept->used == 0) {
        sounds_.remove(handle);
        return;
    }
    kept->forgotten = true;
    for (std::uint32_t i = 0; i < slots_.size(); ++i) {
        if (slots_[i].used && slots_[i].sound == handle) {
            stop({i, slots_[i].round});
        }
    }
}

PlayingId Mixer::play(SoundHandle sound, const Play& how) {
    Kept* const kept = sounds_.find(sound);
    if (!ENGINE_SHOULD(kept != nullptr && !kept->forgotten)) {
        return {};
    }
    const PlayingId id = begin(kept->sound.get(), sound, nullptr, how);
    kept->used += id ? 1 : 0;
    return id;
}
PlayingId Mixer::play(std::shared_ptr<Stream> stream, const Play& how) { return ENGINE_SHOULD(stream != nullptr) ? begin(nullptr, {}, std::move(stream), how) : PlayingId{}; }

PlayingId Mixer::begin(const Sound* sound, SoundHandle handle, std::shared_ptr<Stream> stream, const Play& how) {
    if (!listened_) {
        return {};
    }
    if (free_.empty()) {
        collect();
    }
    if (free_.empty() || !ENGINE_SHOULD((!how.at || sane(*how.at)) && sane(how.velocity))) {
        return {};
    }
    const std::uint32_t place = free_.back();
    free_.pop_back();
    Slot& slot = slots_[place];
    ++slot.round, slot.used = true, slot.sound = handle, slot.stream = std::move(stream);
    Out order{};
    order.what = Order::What::begin, order.who = {place, slot.round}, order.sound = sound, order.stream = slot.stream.get(), order.play = how;
    Play& play = order.play;
    play.volume = sane(play.volume, 0, kLoudest), play.pitch = sane(play.pitch, kLowest, kHighest), play.important = sane(play.important, 0, 1e6F), play.hidden = sane(play.hidden, 0, 1);
    play.near = sane(play.near, 0.01F, 1e6F), play.far = std::max(sane(play.far, 0.01F, 1e7F), play.near * 1.001F), play.fades_in = sane(play.fades_in, 0, 600);
    send(order);
    return order.who;
}

void Mixer::move(PlayingId id, Place at, Vec3 velocity) {
    if (plays(id) && ENGINE_SHOULD(sane(at) && sane(velocity))) {
        Out order{};
        order.what = Order::What::move, order.who = id, order.at = at, order.velocity = velocity;
        send(order);
    }
}
void Mixer::set_volume(PlayingId id, float volume) {
    if (plays(id)) {
        Out order{};
        order.what = Order::What::volume, order.who = id, order.value = sane(volume, 0, kLoudest);
        send(order);
    }
}
void Mixer::set_pitch(PlayingId id, float pitch) {
    if (plays(id)) {
        Out order{};
        order.what = Order::What::pitch, order.who = id, order.value = sane(pitch, kLowest, kHighest);
        send(order);
    }
}
void Mixer::set_hidden(PlayingId id, float hidden) {
    if (plays(id)) {
        Out order{};
        order.what = Order::What::hide, order.who = id, order.value = sane(hidden, 0, 1);
        send(order);
    }
}
void Mixer::stop(PlayingId id, float seconds) {
    if (plays(id)) {
        Out order{};
        order.what = Order::What::stop, order.who = id, order.value = sane(seconds, 0, 600);
        send(order);
    }
}
void Mixer::listen(const Ears& ears) {
    if (ENGINE_SHOULD(sane(ears.at) && sane(ears.right) && sane(ears.ahead) && sane(ears.velocity))) {
        Out order{};
        order.what = Order::What::ears, order.at = ears.at, order.right = ears.right, order.ahead = ears.ahead, order.velocity = ears.velocity;
        send(order);
    }
}
void Mixer::set_room(const EchoingRoom& room) {
    Out order{};
    order.what = Order::What::room, order.room = {.seconds = sane(room.seconds, 0, 30), .amount = sane(room.amount, 0, 1), .soft = sane(room.soft, 0, 1)};
    send(order);
}
void Mixer::set_volume(Bus bus, float volume) {
    Out order{};
    order.what = Order::What::bus, order.bus = static_cast<std::uint8_t>(bus), order.value = sane(volume, 0, kLoudest);
    send(order);
}
void Mixer::set_volume(float volume) {
    Out order{};
    order.what = Order::What::bus, order.bus = kBuses, order.value = sane(volume, 0, kLoudest);
    send(order);
}

// In order: nobody is told to stop before they were told to begin.
void Mixer::send(const Out& order) {
    if (!listened_) {
        return;
    }
    if (!waiting_.empty() || !voices_->orders.push(order)) {
        waiting_.push_back(order);
    }
}

void Mixer::somebody_listens(bool yes) {
    ENGINE_MUST(numbers().playing == 0);  // or they would never end
    listened_ = yes;
}

void Mixer::tick() {
    std::size_t sent = 0;
    while (sent < waiting_.size() && voices_->orders.push(waiting_[sent])) {
        ++sent;
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + static_cast<std::ptrdiff_t>(sent));
    collect();
}

void Mixer::collect() {
    for (PlayingId id; voices_->ended.pop(id);) {
        Slot& slot = slots_[id.slot];
        ENGINE_MUST(slot.used && slot.round == id.round);
        if (Kept* const kept = sounds_.find(slot.sound); kept != nullptr && --kept->used == 0 && kept->forgotten) {
            sounds_.remove(slot.sound);
        }
        slot.used = false, slot.sound = {}, slot.stream.reset();
        free_.push_back(id.slot);
    }
}

MixerNumbers Mixer::numbers() const {
    return {.playing = static_cast<std::uint32_t>(kMostPlaying - free_.size()), .heard = voices_->heard.load(std::memory_order_relaxed), .loudest = voices_->loudest.load(std::memory_order_relaxed), .starved = voices_->starved.load(std::memory_order_relaxed)};
}

void Mixer::fill(std::span<float> out) { voices_->fill(out); }

}  // namespace engine
