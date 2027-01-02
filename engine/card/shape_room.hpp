// Room on the card for the corners, triangles and extras of many shapes in a few large buffers. To bind a buffer costs the processor more the more of them a picture
// uses, for SDL looks each time through all that it has used so far. What lies in the same buffer is bound once.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "engine/base/room.hpp"
#include "engine/card/named.hpp"

namespace engine {

class ShapeRoom {
    struct Block {
        CardBuffer buffer;
        Room room;
    };

public:
    class Lot {  // a few of the things in a large buffer, or a buffer of its own. It goes back when it is destroyed, and may outlive the ShapeRoom
    public:
        Lot() = default;
        Lot(CardBuffer own, std::uint32_t count) : block_(std::make_shared<Block>(Block{std::move(own), Room(0)})), count_(count) {}
        Lot(Lot&& other) noexcept : block_(std::move(other.block_)), first_(other.first_), count_(other.count_), shared_(other.shared_) { other.block_.reset(); }
        Lot& operator=(Lot&& other) noexcept;
        Lot(const Lot&) = delete;
        Lot& operator=(const Lot&) = delete;
        ~Lot() { give_back(); }
        SDL_GPUBuffer* buffer() const { return block_ ? block_->buffer.get() : nullptr; }
        std::uint32_t first() const { return first_; }  // where it begins, in things
        bool shared() const { return shared_; }         // others lie in the same buffer: what is sent there may not take other memory for it
        explicit operator bool() const { return block_ != nullptr; }

    private:
        friend class ShapeRoom;
        void give_back();
        std::shared_ptr<Block> block_;
        std::uint32_t first_ = 0, count_ = 0;
        bool shared_ = false;
    };

    // `each`: bytes of one thing. The first buffer holds `least` of them, each further one twice as many, up to `most`; what is larger gets one of its own size.
    ShapeRoom(SDL_GPUDevice* device, const char* name, SDL_GPUBufferUsageFlags usage, std::uint32_t each, std::uint32_t least, std::uint32_t most)
        : device_(device), name_(name), usage_(usage), each_(each), next_(least), most_(most) {}

    // What was given back may be given out at once, though the card still draws with it: it takes up what it is sent in the order in which it was told.
    Lot keep(std::span<const std::byte> bytes);
    void tidy();  // gives back to the card what nothing lies in any more
    std::size_t buffers() const { return blocks_.size(); }

private:
    SDL_GPUDevice* device_;
    const char* name_;
    SDL_GPUBufferUsageFlags usage_;
    std::uint32_t each_, next_, most_;
    std::vector<std::shared_ptr<Block>> blocks_;
};

}  // namespace engine
