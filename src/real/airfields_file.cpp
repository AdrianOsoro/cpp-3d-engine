// A list of airfields or of grounds as a file of text: a line with the format's version, the number of entries and a checksum of the rest,
// then one line for each, "runway|16/34|45|sealed|x z x z ...", in blocks.
#include "real/airfields.hpp"

#include <unistd.h>
#include <zlib.h>

#include <array>
#include <atomic>
#include <charconv>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <print>
#include <set>
#include <stdexcept>
#include <string_view>

namespace real {

namespace {

constexpr std::array<std::string_view, 9> kKinds{"runway", "taxiway", "stand", "helipad", "circuit", "gallop", "turf", "turf_hole", "enclosure"};  // in the order of StripKind

std::uint32_t checksum(std::string_view text) { return static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const unsigned char*>(text.data()), static_cast<uInt>(text.size()))); }

template <typename T>
T number(std::string_view text) {
    T value{};
    const auto [end, problem] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (problem != std::errc{} || end != text.data() + text.size()) {
        throw std::runtime_error("not a number: " + std::string(text));
    }
    return value;
}
// The text up to the mark, which is taken off with it.
std::string_view cut(std::string_view& rest, char mark) {
    const std::size_t end = rest.find(mark);
    if (end == rest.npos) {
        throw std::runtime_error("damaged content");
    }
    const std::string_view part = rest.substr(0, end);
    rest.remove_prefix(end + 1);
    return part;
}

std::string text_of(const std::vector<AirStrip>& strips, std::string_view title) {
    std::string body;
    for (const AirStrip& s : strips) {
        body += std::format("{}|{}|{}|{}|", kKinds[static_cast<std::size_t>(s.kind)], s.ref, s.width, s.grass ? "grass" : "sealed");
        for (std::size_t i = 0; i < s.points.size(); ++i) {
            body += std::format("{}{:.1f} {:.1f}", i == 0 ? "" : " ", s.points[i].x, s.points[i].z);
        }
        body += '\n';
    }
    return std::format("{} {} {}\n", title, strips.size(), checksum(body)) + body;
}

AirStrip strip_of(std::string_view line) {
    AirStrip s;
    const std::string_view kind = cut(line, '|');
    const auto known = std::ranges::find(kKinds, kind);
    if (known == kKinds.end()) {
        throw std::runtime_error("unknown kind " + std::string(kind));
    }
    s.kind = static_cast<StripKind>(known - kKinds.begin());
    s.ref = cut(line, '|');
    s.width = number<int>(cut(line, '|'));
    s.grass = cut(line, '|') == "grass";
    std::string points(line);
    points += ' ';
    for (std::string_view rest = points; !rest.empty();) {
        const double x = number<double>(cut(rest, ' '));
        s.points.push_back({x, number<double>(cut(rest, ' '))});
    }
    return s;
}

std::vector<AirStrip> strips_of(std::string_view text, std::string_view title) {
    std::string_view head = cut(text, '\n');
    if (!head.starts_with(title) || head.size() <= title.size() || head[title.size()] != ' ') {
        throw std::runtime_error("not a list of " + std::string(title.substr(0, title.find(' '))) + " of this version");
    }
    head.remove_prefix(title.size() + 1);
    const auto count = number<std::size_t>(cut(head, ' '));
    if (number<std::uint32_t>(head) != checksum(text)) {
        throw std::runtime_error("damaged content");
    }
    std::vector<AirStrip> strips;
    while (!text.empty()) {
        strips.push_back(strip_of(cut(text, '\n')));
    }
    if (strips.size() != count) {
        throw std::runtime_error("another number of entries than expected");
    }
    return strips;
}

std::string content_of(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot read " + path.string());
    }
    return {std::istreambuf_iterator<char>(file), {}};
}

}  // namespace

std::filesystem::path airfields_file(const std::filesystem::path& tiles, const StripList& which) { return tiles / which.file; }

std::shared_ptr<const Airfields> load_airfields(const std::filesystem::path& tiles, const StripList& which) {
    struct Known {
        std::filesystem::file_time_type written;
        std::uintmax_t size = 0;
        std::shared_ptr<const Airfields> list;
    };
    static std::mutex lock;
    static std::map<std::filesystem::path, Known> known;
    const auto path = airfields_file(tiles, which);
    const std::scoped_lock held(lock);  // the others wait for the one that reads
    std::error_code missing;
    const auto written = std::filesystem::last_write_time(path, missing);
    if (missing) {
        if (std::filesystem::exists(path)) {
            throw std::runtime_error("cannot read " + path.string());
        }
        known.erase(path);
        return nullptr;
    }
    const auto size = std::filesystem::file_size(path);
    if (const auto found = known.find(path); found != known.end() && found->second.written == written && found->second.size == size) {
        return found->second.list;
    }
    try {
        auto list = airfields_of(strips_of(content_of(path), which.title));
        known[path] = {written, size, list};
        return list;
    } catch (const std::runtime_error& problem) {
        throw std::runtime_error(path.string() + ": " + problem.what());
    }
}

std::shared_ptr<const Airfields> airfields_beside(const std::filesystem::path& tiles, const StripList& which) {
    try {
        return load_airfields(tiles, which);
    } catch (const std::exception& problem) {
        static std::mutex lock;
        static std::set<std::string_view> said;
        const std::scoped_lock held(lock);
        if (said.insert(which.file).second) {
            std::println(stderr, "goes on without {}: {}", which.file, problem.what());
        }
        return nullptr;
    }
}

bool save_airfields(const std::filesystem::path& tiles, const std::vector<AirStrip>& strips, const StripList& which) {
    const auto path = airfields_file(tiles, which);
    const std::string text = text_of(strips, which.title);
    if (std::filesystem::exists(path) && content_of(path) == text) {
        return false;
    }
    std::filesystem::create_directories(tiles);
    // Written beside the old file and then put in its place, so nobody ever reads half a list.
    static std::atomic<unsigned> count = 0;
    auto fresh = path;
    fresh += "." + std::to_string(getpid()) + "." + std::to_string(count++) + ".part";
    std::ofstream file(fresh, std::ios::binary);
    file << text;
    file.close();
    if (!file) {
        std::error_code ignored;
        std::filesystem::remove(fresh, ignored);
        throw std::runtime_error("cannot write " + fresh.string());
    }
    std::filesystem::rename(fresh, path);
    return true;
}

}  // namespace real
