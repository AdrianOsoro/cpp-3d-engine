// How the things in the row look, small and flat. To know how a block looks its colours have to be looked up in a file, which takes a
// few milliseconds, too long for a frame. So an errand does it, for all that are missing at once.
#pragma once

#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/base/errands.hpp"
#include "engine/menu/hud.hpp"

namespace tools {

class RowPictures {
public:
    RowPictures(std::filesystem::path colours, engine::Errands& errands) : colours_(std::move(colours)), errands_(errands) {}
    // Once in each frame, also behind the menu, so that they are there when playing begins. Empty names are places without a thing.
    // True if they look different than at the last call, because the names are others or a picture has come. Otherwise it asks for no
    // memory, and whoever keeps what of() said may go on using it.
    bool want(std::span<const std::string> names);
    // A thing without a name until its errand is done.
    const engine::RowThing& of(const std::string& name) const;

private:
    using Things = std::unordered_map<std::string, engine::RowThing>;
    struct Shared {
        std::mutex mutex;
        Things fresh;
    };
    std::filesystem::path colours_;
    engine::Errands& errands_;
    std::shared_ptr<Shared> shared_ = std::make_shared<Shared>();  // an errand may end after this has gone
    std::set<std::string, std::less<>> asked_;
    Things known_;
    std::vector<std::string> wanted_;  // at the last call
};

}  // namespace tools
