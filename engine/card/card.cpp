#include "engine/card/card.hpp"

#include "engine/card/checks.hpp"
#include "engine/card/parts.hpp"

namespace engine {

std::unique_ptr<Card> Card::open(Desktop desktop, std::string& why, bool careful) {
    if (desktop == Desktop::none) {
        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_OVERRIDE);
        SDL_SetHint(SDL_HINT_ASSERT, "abort");  // a mistake ends a test at once instead of asking someone who is not there
    }
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        why = std::string("no screen: ") + SDL_GetError();
        return nullptr;
    }
    const bool checks = find_checks();
    SDL_GPUDevice* const device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, careful || checks, nullptr);
    if (device == nullptr) {
        why = std::string("no graphics card that can be used: ") + SDL_GetError();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        return nullptr;
    }
    return std::unique_ptr<Card>(new Card(device));
}

Card::~Card() {
    SDL_DestroyGPUDevice(device_);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

std::string Card::name() const {
    const SDL_PropertiesID about = SDL_GetGPUDeviceProperties(device_);
    return std::string(SDL_GetStringProperty(about, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown card")) + ", " +
           SDL_GetStringProperty(about, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, SDL_GetGPUDeviceDriver(device_));
}

void Card::wait() const { check(SDL_WaitForGPUIdle(device_), "the graphics card does not answer"); }

}  // namespace engine
