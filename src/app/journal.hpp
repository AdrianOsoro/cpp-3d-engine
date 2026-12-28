#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>

// Remembers in the world's own folder what was built there, so that after a restart nobody has to make every region again
// only to find that it is finished. The marks in the world stay the proof: see is_recent().
class Journal {
public:
    struct Entry {
        std::string source;          // which data the region was made from
        std::uint64_t program = 0;   // which version of this program made it
        std::uint64_t fingerprint = 0;
        int bottom = 0, top = 0;
        std::int64_t when = 0;       // seconds since 1970
    };
    using Region = std::pair<int, int>;

    // Without a folder it remembers only while the program runs. Lines that cannot be read, such as one cut off by a power
    // cut, are passed over: those regions are looked at again.
    explicit Journal(std::filesystem::path folder = {});

    std::optional<Entry> find(Region region) const;
    // Written to disk at once. Failing to write is an error, because the work would be lost at the next start.
    void add(Region region, const Entry& entry);
    // The server saves chunks some minutes late, so after a crash the world may lack what was built last. True for what was
    // built less than 20 minutes before the last entry of an earlier run, until it is added again.
    bool is_recent(Region region) const;
    std::size_t size() const { return entries_.size(); }

private:
    std::filesystem::path file_;
    std::map<Region, Entry> entries_;
    std::int64_t doubtful_from_ = 0, doubtful_to_ = 0;
};

// Changes with every new build of this program.
std::uint64_t this_program();
