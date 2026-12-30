// What developers' tools lay over a finished picture, above the menu too. The card only calls it, and knows nothing of what it is.
#pragma once

union SDL_Event;
struct SDL_GPUCommandBuffer;
struct SDL_GPURenderPass;

namespace engine {

class Overlay {
public:
    virtual ~Overlay() = default;
    virtual bool takes(const SDL_Event& event) = 0;  // true: it was meant for the overlay, so the window does nothing with it
    virtual bool wanted() const = 0;                 // in the picture that is being made; if not, the others are not called
    virtual void send(SDL_GPUCommandBuffer* buffer) = 0;
    virtual void draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) = 0;
    virtual void handed_in() = 0;                    // the picture is on its way, whether the overlay is in it or not
};

}  // namespace engine
