// All that is to be heard. The game says what begins, where it is and where the ears are; another thread, which belongs to the loudspeakers, asks for the next
// numbers with fill(). The two never wait for each other.
//
//   const SoundHandle step = mixer.keep(load_sound("step.wav"));
//   mixer.listen({.at = eye, .right = right, .ahead = ahead});
//   mixer.play(step, {.volume = 0.6F, .at = foot});        // once, and forgotten: it ends by itself
//   const PlayingId engine = mixer.play(motor, {.loops = true, .at = car});
//   mixer.move(engine, car, velocity), mixer.set_pitch(engine, revs / 2000);
//   mixer.tick();                                          // once for each picture
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/base/maths.hpp"
#include "engine/sound/echo.hpp"
#include "engine/sound/sound.hpp"
#include "engine/sound/stream.hpp"

namespace engine {

enum class SoundHandle : std::uint32_t {};
struct PlayingId {
    std::uint32_t slot = 0xffffffff, round = 0;
    explicit operator bool() const { return slot != 0xffffffff; }
    friend bool operator==(const PlayingId&, const PlayingId&) = default;
};
enum class Bus : std::uint8_t { effects, voice, music };
inline constexpr std::size_t kBuses = 3;
inline constexpr std::size_t kMostPlaying = 1024;  // at once, heard or not
inline constexpr std::size_t kMostHeard = 64;      // the loudest of them. All others go on in silence, and are heard again when their turn comes

struct Play {
    Bus bus = Bus::effects;
    float volume = 1, pitch = 1;     // pitch 2: an octave higher, and twice as fast. What comes from the disk keeps its pitch
    bool loops = false;              // of what comes from the disk, the Stream says it
    float important = 1;             // of two that are equally loud, the more important one is heard
    std::optional<Place> at{};       // nowhere: in both ears alike, such as music
    Vec3 velocity{};                 // metres a second: whatever comes nearer sounds higher
    float near = 1, far = 60;        // metres: as loud as it was recorded up to there, and beyond the other not to be heard
    float hidden = 0;                // 0 to 1: how much of a wall stands between
    float fades_in = 0;              // seconds
};
struct Ears {
    Place at;
    Vec3 right{1, 0, 0}, ahead{0, 0, -1};  // length 1
    Vec3 velocity{};
};
struct MixerNumbers {
    std::uint32_t playing = 0, heard = 0;  // silent ones too; and those that are mixed
    float loudest = 0;                     // of the last piece, 0 to 1
    std::uint64_t starved = 0;             // numbers that did not come from the disk in time
};

class Voices;

class Mixer {
public:
    Mixer();
    ~Mixer();  // nobody may be in fill() any more
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    // For one thread, the game's.
    // False: there are no loudspeakers, so nobody will call fill(). Then play() plays nothing, and orders do not pile up.
    void somebody_listens(bool yes);
    SoundHandle keep(Sound sound);    // throws std::invalid_argument, see must_fit()
    void forget(SoundHandle handle);  // whatever still plays it fades within 5 ms, and only then is its memory free
    // Nothing if the sound was given back, or if kMostPlaying play already.
    PlayingId play(SoundHandle sound, const Play& how = {});
    PlayingId play(std::shared_ptr<Stream> stream, const Play& how = {.bus = Bus::music});
    // These do nothing for one that has ended. Nothing jumps: each goes to its new value within 5 ms.
    void move(PlayingId id, Place at, Vec3 velocity = {});
    void set_volume(PlayingId id, float volume);
    void set_pitch(PlayingId id, float pitch);
    void set_hidden(PlayingId id, float hidden);
    void stop(PlayingId id, float seconds = 0);
    bool plays(PlayingId id) const { return id.slot < slots_.size() && slots_[id.slot].used && slots_[id.slot].round == id.round; }
    void listen(const Ears& ears);
    void set_room(const EchoingRoom& room);       // in which the ears are
    void set_volume(Bus bus, float volume);
    void set_volume(float volume);         // of everything
    void tick();                           // sends on what the queue had no room for, and gives back what has ended
    MixerNumbers numbers() const;

    // For one other thread: the next numbers, left and right by turns.
    void fill(std::span<float> out);

private:
    struct Kept {
        std::unique_ptr<const Sound> sound;
        std::uint32_t used = 0;  // by so many that play
        bool forgotten = false;
    };
    struct Slot {
        std::uint32_t round = 0;
        bool used = false;
        SoundHandle sound{};
        std::shared_ptr<Stream> stream;
    };
    struct Out;  // an order on its way
    PlayingId begin(const Sound* sound, SoundHandle handle, std::shared_ptr<Stream> stream, const Play& how);
    void send(const Out& order);
    void collect();

    Handles<SoundHandle, Kept> sounds_;
    std::vector<Slot> slots_;
    std::vector<std::uint32_t> free_;
    std::vector<Out> waiting_;
    bool listened_ = true;
    std::unique_ptr<Voices> voices_;
};

}  // namespace engine
