#include "app/journal.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace {

constexpr std::int64_t kSavedLate = 20 * 60;
constexpr const char* kName = "mc-world-built.txt";

std::string line_of(Journal::Region region, const Journal::Entry& e) {
    std::ostringstream line;
    line << region.first << ' ' << region.second << ' ' << e.source << ' ' << e.program << ' ' << e.fingerprint << ' ' << e.bottom << ' ' << e.top << ' ' << e.when;
    return line.str();
}

}  // namespace

Journal::Journal(std::filesystem::path folder) {
    if (folder.empty()) {
        return;
    }
    file_ = folder / kName;
    std::ifstream in(file_);
    std::int64_t last = 0;
    for (std::string text; std::getline(in, text);) {
        std::istringstream line(text);
        Region region;
        Entry e;
        std::string end;
        // The last word shows that the line is whole: a number cut short would still be a number.
        if (line >> region.first >> region.second >> e.source >> e.program >> e.fingerprint >> e.bottom >> e.top >> e.when >> end && end == ".") {
            entries_[region] = e;
            last = std::max(last, e.when);
        }
    }
    doubtful_from_ = last - kSavedLate;
    doubtful_to_ = last;
}

std::optional<Journal::Entry> Journal::find(Region region) const {
    const auto at = entries_.find(region);
    return at == entries_.end() ? std::nullopt : std::optional(at->second);
}

void Journal::add(Region region, const Entry& entry) {
    entries_[region] = entry;
    doubtful_to_ = std::min(doubtful_to_, entry.when - 1);  // what is added now belongs to this run
    if (file_.empty()) {
        return;
    }
    std::ofstream out(file_, std::ios::app);
    out << '\n' << line_of(region, entry) << " .\n" << std::flush;  // the first line break ends whatever was cut off before
    if (!out) {
        throw std::runtime_error("cannot write to " + file_.string());
    }
}

bool Journal::is_recent(Region region) const {
    const auto at = entries_.find(region);
    return at != entries_.end() && at->second.when >= doubtful_from_ && at->second.when <= doubtful_to_;
}

std::uint64_t this_program() {
    static const std::uint64_t hash = [] {
        std::ifstream in("/proc/self/exe", std::ios::binary);
        std::uint64_t value = 0xcbf29ce484222325;
        std::array<char, 65536> piece{};
        while (in.read(piece.data(), piece.size()) || in.gcount() > 0) {
            for (std::streamsize i = 0; i < in.gcount(); ++i) {
                value = (value ^ static_cast<unsigned char>(piece[static_cast<std::size_t>(i)])) * 0x100000001b3;
            }
        }
        return value;
    }();
    return hash;
}
