// The loudspeakers, or headphones: whatever the desktop plays sound with. If it chooses another one during play, the sound moves there.
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

struct SDL_AudioStream;

namespace engine {

class Mixer;

class Loudspeaker {
public:
    // Begins to ask `mixer` for sound at once, on a thread of its own, 256 numbers at a time. The mixer must outlive it. Null, and `why`, if there is none.
    static std::unique_ptr<Loudspeaker> open(Mixer& mixer, std::string& why);
    ~Loudspeaker();
    Loudspeaker(const Loudspeaker&) = delete;
    Loudspeaker& operator=(const Loudspeaker&) = delete;

    struct Numbers {
        std::uint64_t pieces = 0, late = 0;  // late: took longer to make than to play, so there may have been a gap
        double longest = 0;                  // milliseconds for one piece of 5.3
    };
    Numbers numbers() const { return {.pieces = pieces_, .late = late_, .longest = longest_}; }

private:
    explicit Loudspeaker(Mixer& mixer) : mixer_(mixer) {}
    static void wanted(void* self, SDL_AudioStream* stream, int more, int all);

    Mixer& mixer_;
    SDL_AudioStream* stream_ = nullptr;
    std::atomic<std::uint64_t> pieces_ = 0, late_ = 0;
    std::atomic<double> longest_ = 0;
};

}  // namespace engine
