#include "engine/tools/smooth_street/map_cut.hpp"

#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <stdexcept>

#include "engine/base/files.hpp"

namespace street {

namespace {

constexpr std::string_view kFirst = "street cut 1";

// A word without blanks: those are written as '_', and what is '_' or '%' itself as %5F and %25.
std::string plain(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c == ' ') {
            out += '_';
        } else if (c == '_' || c == '%' || static_cast<unsigned char>(c) < ' ') {
            out += std::format("%{:02X}", static_cast<unsigned char>(c));
        } else {
            out += c;
        }
    }
    return out.empty() ? "%" : out;
}

class Reader {
public:
    explicit Reader(std::string_view text) : rest_(text) {}
    bool done() {
        skip();
        return rest_.empty();
    }
    std::string_view word() {
        skip();
        const std::string_view out = rest_.substr(0, rest_.find_first_of(" \n"));
        if (out.empty()) {
            throw std::runtime_error("it ends too early");
        }
        rest_.remove_prefix(out.size());
        return out;
    }
    std::string text() {
        const std::string_view from = word();
        std::string out;
        for (std::size_t i = 0; i < from.size(); ++i) {
            if (from[i] == '%' && i + 2 < from.size()) {
                int c = 0;
                std::from_chars(from.data() + i + 1, from.data() + i + 3, c, 16);
                out += static_cast<char>(c);
                i += 2;
            } else if (from[i] != '%') {
                out += from[i] == '_' ? ' ' : from[i];
            }
        }
        return out;
    }
    template <typename T>
    T number() {
        const std::string_view from = word();
        T out{};
        if (std::from_chars(from.data(), from.data() + from.size(), out).ptr != from.data() + from.size()) {
            throw std::runtime_error("not a number: " + std::string(from));
        }
        return out;
    }
    std::size_t count() {
        const auto out = number<std::size_t>();
        if (out > rest_.size()) {  // each takes at least one letter
            throw std::runtime_error("more than the file holds");
        }
        return out;
    }
    Point point() {
        const double x = number<double>();
        return {x, number<double>()};
    }
    Line line() {
        Line out(count());
        for (Point& p : out) {
            p = point();
        }
        return out;
    }
    std::vector<Line> lines() {
        std::vector<Line> out(count());
        for (Line& l : out) {
            l = line();
        }
        return out;
    }

private:
    void skip() { rest_.remove_prefix(std::min(rest_.find_first_not_of(" \n"), rest_.size())); }
    std::string_view rest_;
};

void write(std::string& to, const Line& line) {
    std::format_to(std::back_inserter(to), " {}", line.size());
    for (const Point& p : line) {
        std::format_to(std::back_inserter(to), " {:.3f} {:.3f}", p.x, p.z);
    }
}
void write(std::string& to, const std::vector<Line>& lines) {
    std::format_to(std::back_inserter(to), " {}", lines.size());
    for (const Line& line : lines) {
        write(to, line);
    }
}

}  // namespace

std::string_view Thing::word(std::string_view key) const {
    const auto found = words.find(key);
    return found == words.end() ? std::string_view{} : std::string_view{found->second};
}

std::string written(const MapCut& cut) {
    std::string out(kFirst);
    const auto into = std::back_inserter(out);
    for (const Slice& s : cut.slices) {
        std::format_to(into, "\nslice {} {:.2f} {:.2f} {:.2f} {} {}", s.structure, s.low, s.high, s.foot, plain(s.kind), plain(s.roof));
        write(out, s.outline), write(out, s.holes);
    }
    for (const Thing& t : cut.things) {
        std::format_to(into, "\nthing {} {} {}", t.id, t.closed ? 1 : 0, t.words.size());
        for (const auto& [key, value] : t.words) {
            std::format_to(into, " {} {}", plain(key), plain(value));
        }
        write(out, t.line), write(out, t.holes);
    }
    for (const Tree& t : cut.trees) {
        std::format_to(into, "\ntree {:.3f} {:.3f} {} {:.2f}", t.at.x, t.at.z, plain(t.kind), t.trunk);
    }
    for (const Piece& p : cut.pieces) {
        std::format_to(into, "\npiece {:.3f} {:.3f} {} {}", p.at.x, p.at.z, plain(p.kind), plain(p.what));
    }
    out += '\n';
    return out;
}

MapCut read_cut(std::string_view text) {
    if (!text.starts_with(kFirst)) {
        throw std::runtime_error("this is no cut of the map, or an older one: make it again with --cut");
    }
    Reader in(text.substr(kFirst.size()));
    MapCut out;
    while (!in.done()) {
        const std::string_view what = in.word();
        if (what == "slice") {
            Slice s;
            s.structure = in.number<std::int64_t>();
            s.low = in.number<double>(), s.high = in.number<double>(), s.foot = in.number<double>();
            s.kind = in.text(), s.roof = in.text();
            s.outline = in.line(), s.holes = in.lines();
            out.slices.push_back(std::move(s));
        } else if (what == "thing") {
            Thing t;
            t.id = in.number<std::int64_t>();
            t.closed = in.number<int>() != 0;
            for (std::size_t left = in.count(); left > 0; --left) {
                std::string key = in.text();
                t.words.insert_or_assign(std::move(key), in.text());
            }
            t.line = in.line(), t.holes = in.lines();
            out.things.push_back(std::move(t));
        } else if (what == "tree") {
            Tree t;
            t.at = in.point();
            t.kind = in.text();
            t.trunk = in.number<double>();
            out.trees.push_back(std::move(t));
        } else if (what == "piece") {
            Piece p;
            p.at = in.point();
            p.kind = in.text(), p.what = in.text();
            out.pieces.push_back(std::move(p));
        } else {
            throw std::runtime_error("what is '" + std::string(what) + "'?");
        }
    }
    return out;
}

MapCut load_cut(const std::filesystem::path& file) {
    const engine::InputFile from(file);
    const engine::Bytes bytes = from.read(0, from.size());
    try {
        return read_cut({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    } catch (const std::runtime_error& error) {
        throw std::runtime_error(file.string() + ": " + error.what());
    }
}

void save_cut(const std::filesystem::path& file, const MapCut& cut) {
    const std::string text = written(cut);
    std::filesystem::create_directories(file.parent_path());
    engine::write_file(file, {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
}

}  // namespace street
