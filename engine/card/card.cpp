#include "engine/card/card.hpp"

#include "engine/card/checks.hpp"
#include "engine/card/parts.hpp"

namespace engine {

namespace {

// Null if it cannot be made; SDL_GetError() then has the reason.
SDL_GPUDevice* make_device(bool checks) {
    const SDL_PropertiesID wishes = SDL_CreateProperties();
    if (wishes == 0) {
        return nullptr;  // any further call would put a later reason in place of this one
    }
    SDL_SetBooleanProperty(wishes, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
    SDL_SetBooleanProperty(wishes, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, checks);
    SDL_SetBooleanProperty(wishes, SDL_PROP_GPU_DEVICE_CREATE_VULKAN_REQUIRE_HARDWARE_ACCELERATION_BOOLEAN, true);  // never a program that plays the card, such as llvmpipe
    SDL_GPUDevice* const device = SDL_CreateGPUDeviceWithProperties(wishes);
    SDL_DestroyProperties(wishes);
    return device;
}

}  // namespace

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
    if (careful || checks) {
        // Vulkan's checks warn since 1.4.363 of how SDL itself changes pictures with depth. It is right today, only not for an extension that is not in use.
        setenv("VK_LAYER_MESSAGE_ID_FILTER", "0x9b0d5645", 0);
    }
    SDL_GPUDevice* const device = make_device(careful || checks);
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
