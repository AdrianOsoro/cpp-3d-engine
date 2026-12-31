#include "engine/card/loudspeaker.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>

#include "engine/base/timing.hpp"
#include "engine/sound/mixer.hpp"

namespace engine {

namespace {

constexpr int kPiece = 256;  // numbers for each ear: 5.3 ms
constexpr double kPlays = 1000.0 * kPiece / kSoundRate;

}  // namespace

std::unique_ptr<Loudspeaker> Loudspeaker::open(Mixer& mixer, std::string& why) {
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "256");
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "game");
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        why = SDL_GetError();
        return nullptr;
    }
    std::unique_ptr<Loudspeaker> out(new Loudspeaker(mixer));
    const SDL_AudioSpec as{.format = SDL_AUDIO_F32, .channels = 2, .freq = kSoundRate};
    out->stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &as, wanted, out.get());
    if (out->stream_ == nullptr || !SDL_ResumeAudioStreamDevice(out->stream_)) {
        why = SDL_GetError();
        return nullptr;
    }
    return out;
}

Loudspeaker::~Loudspeaker() {
    SDL_DestroyAudioStream(stream_);  // waits until nobody is in wanted() any more
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Loudspeaker::wanted(void* self, SDL_AudioStream* stream, int more, int) {
    Loudspeaker& me = *static_cast<Loudspeaker*>(self);
    std::array<float, 2 * static_cast<std::size_t>(kPiece)> piece;
    for (int bytes = 0; bytes < more; bytes += static_cast<int>(sizeof piece)) {
        const Stopwatch watch;
        me.mixer_.fill(piece);
        const double took = watch.seconds() * 1000;
        SDL_PutAudioStreamData(stream, piece.data(), static_cast<int>(sizeof piece));
        me.pieces_.fetch_add(1, std::memory_order_relaxed);
        me.late_.fetch_add(took > kPlays ? 1 : 0, std::memory_order_relaxed);
        me.longest_.store(std::max(me.longest_.load(std::memory_order_relaxed), took), std::memory_order_relaxed);  // only this thread writes it
    }
}

}  // namespace engine
