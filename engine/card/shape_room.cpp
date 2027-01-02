#include "engine/card/shape_room.hpp"

#include <algorithm>
#include <format>
#include <limits>
#include <stdexcept>
#include <utility>

#include "engine/card/painter_parts.hpp"

namespace engine {

void ShapeRoom::Lot::give_back() {
    if (block_ && shared_) {
        block_->room.give_back(first_, count_);
    }
    block_.reset();
}

ShapeRoom::Lot& ShapeRoom::Lot::operator=(Lot&& other) noexcept {
    if (this != &other) {
        give_back();
        block_ = std::exchange(other.block_, nullptr), first_ = other.first_, count_ = other.count_, shared_ = other.shared_;
    }
    return *this;
}

ShapeRoom::Lot ShapeRoom::keep(std::span<const std::byte> bytes) {
    if (bytes.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument(std::format("{}: {} bytes are more than the graphics card takes at once, which is 4 GiB", name_, bytes.size()));
    }
    Lot out;
    out.count_ = static_cast<std::uint32_t>(bytes.size() / each_);
    for (const std::shared_ptr<Block>& block : blocks_) {
        if (const auto first = block->room.take(out.count_)) {
            out.block_ = block, out.first_ = *first, out.shared_ = true;
            break;
        }
    }
    if (!out.block_) {
        const std::uint32_t size = std::max(out.count_, next_);
        blocks_.push_back(std::make_shared<Block>(Block{make_buffer(device_, name_, usage_, size * each_), Room(size)}));
        next_ = std::min(2 * next_, most_);
        out.block_ = blocks_.back(), out.first_ = *out.block_->room.take(out.count_), out.shared_ = true;
    }
    fill(device_, name_, out.buffer(), out.first_ * each_, bytes);
    return out;
}

void ShapeRoom::tidy() {
    std::erase_if(blocks_, [](const std::shared_ptr<Block>& block) { return block->room.used() == 0; });
}

}  // namespace engine
