// The graphics card, opened through SDL. No header of this folder shows anything of SDL, so programs that use a window or
// the card need to know only this engine.
#pragma once

#include <memory>
#include <string>

struct SDL_GPUDevice;

namespace engine {

enum class Desktop : bool {
    none,  // pictures only: nothing appears on the desktop, and mouse and keyboard are left alone. For tests and tools
    yes,
};

class Card {
public:
    // Nothing, and the reason in `why`, on a computer without a card that can be used. `careful` lets SDL check every call, and
    // Vulkan's own checks too where they are found. Both are slow. Debug builds are always careful, see checks.cpp.
    static std::unique_ptr<Card> open(Desktop desktop, std::string& why, bool careful = false);
    ~Card();
    Card(const Card&) = delete;
    Card& operator=(const Card&) = delete;

    std::string name() const;  // of the card and its driver
    SDL_GPUDevice* device() const { return device_; }
    void wait() const;  // until everything that was asked for is done

private:
    explicit Card(SDL_GPUDevice* device) : device_(device) {}
    SDL_GPUDevice* device_;
};

}  // namespace engine
