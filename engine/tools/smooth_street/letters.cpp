#include "engine/tools/smooth_street/letters.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace street {

namespace {

// Each letter is drawn on a field 4 wide and 6 high: lines through points, written as two figures each, x and y; a blank begins a new line.
// Round ones go through enough points to look round from the street.
const std::map<char, std::string_view>& drawn() {
    static const std::map<char, std::string_view> kAll{
        {'A', "002640 1232"}, {'B', "00062635443323033340414030100"}, {'C', "4130201001052636455"}, {'D', "00062645412000"}, {'E', "40000646 0333"}, {'F', "000646 0333"}, {'G', "45362615040211203041434323"}, {'H', "0006 4046 0343"},
        {'I', "2026"}, {'J', "46413020100111"}, {'K', "0006 4603 1440"}, {'L', "060040"}, {'M', "0006234640"}, {'N', "00064046"}, {'O', "20110205162635444231201"}, {'P', "00062636454434230323"}, {'Q', "2011020516263544423120 2240"},
        {'R', "000626364544342303 2340"}, {'S', "01102031413303041626354"}, {'T', "0646 2620"}, {'U', "060110203041464"}, {'V', "062046"}, {'W', "0610233046"}, {'X', "0046 0640"}, {'Y', "0623 462320"}, {'Z', "06460040"},
        {'0', "20110205162635444231201"}, {'1', "142620"}, {'2', "05162635440040"}, {'3', "061626354433234241302000"}, {'4', "36024230 3630"}, {'5', "4606032334413020100"}, {'6', "4626040110203041423303"}, {'7', "064610"}, {'8', "2313041626453433 2302011030414233"}, {'9', "4323131405163645432000"},
        {'&', "402415263514131201102042"}, {'.', "2021"}, {'-', "1333"}, {'\'', "2625"}, {'/', "0046"}, {'!', "2622 2120"}, {'*', "2333 2335 2315 2313 2311 2331"}};
    return kAll;
}

using Strokes = std::vector<std::vector<std::array<float, 2>>>;
// The same by plain shapes: written out as arcs where a letter is round.
Strokes strokes_of(char c) {
    Strokes out;
    const auto arc = [&](float x, float y, float rx, float ry, float from, float into) {  // degrees from the right, anticlockwise
        std::vector<std::array<float, 2>> line;
        const int parts = std::max(3, static_cast<int>(std::abs(into - from) / 22));
        for (int i = 0; i <= parts; ++i) {
            const float a = std::lerp(from, into, static_cast<float>(i) / static_cast<float>(parts)) * 3.14159265F / 180;
            line.push_back({x + rx * std::cos(a), y + ry * std::sin(a)});
        }
        out.push_back(std::move(line));
    };
    switch (c) {
        case 'B': out = {{{2.2F, 6}, {0, 6}, {0, 0}, {2.3F, 0}}, {{0, 3.1F}, {2.3F, 3.1F}}}, arc(2.2F, 4.55F, 1.4F, 1.45F, 90, -90), arc(2.3F, 1.55F, 1.6F, 1.55F, 90, -90); return out;
        case 'C': arc(2.2F, 3, 2.2F, 3, 45, 315); return out;
        case 'D': out = {{{1.6F, 0}, {0, 0}, {0, 6}, {1.6F, 6}}}, arc(1.6F, 3, 2.4F, 3, 90, -90); return out;
        case 'G': arc(2.2F, 3, 2.2F, 3, 45, 360), out.push_back({{4.4F, 2.7F}, {2.6F, 2.7F}}); return out;
        case 'J': out = {{{3, 6}, {3, 1.5F}}}, arc(1.5F, 1.5F, 1.5F, 1.5F, 0, -170); return out;
        case 'O':
        case '0': arc(2.2F, 3, c == '0' ? 1.8F : 2.3F, 3, 0, 360); return out;
        case 'P':
        case 'R':
            out = {{{2.2F, 6}, {0, 6}, {0, 0}}, {{0, 2.8F}, {2.2F, 2.8F}}}, arc(2.2F, 4.4F, 1.6F, 1.6F, 90, -90);
            if (c == 'R') {
                out.push_back({{1.9F, 2.8F}, {3.9F, 0}});
            }
            return out;
        case 'Q': arc(2.2F, 3, 2.3F, 3, 0, 360), out.push_back({{2.6F, 1.4F}, {4.3F, -0.3F}}); return out;
        case 'S': arc(1.95F, 4.5F, 1.6F, 1.5F, 35, 270), arc(1.95F, 1.5F, 1.75F, 1.5F, 90, -150); return out;
        case 'U': out = {{{0, 6}, {0, 1.9F}}, {{3.9F, 1.9F}, {3.9F, 6}}}, arc(1.95F, 1.9F, 1.95F, 1.9F, 180, 360); return out;
        case '2': arc(1.9F, 4.3F, 1.8F, 1.7F, 165, -25), out.push_back({{3.55F, 3.6F}, {0, 0}, {3.9F, 0}}); return out;
        case '3': arc(1.8F, 4.5F, 1.6F, 1.5F, 150, -90), arc(1.8F, 1.5F, 1.8F, 1.5F, 90, -150); return out;
        case '5': out = {{{3.6F, 6}, {0.5F, 6}, {0.3F, 3.3F}}}, arc(1.8F, 1.9F, 1.9F, 1.9F, 140, -150); return out;
        case '6': arc(1.95F, 1.9F, 1.9F, 1.9F, 0, 360), out.push_back({{0.1F, 2.2F}, {1.2F, 4.9F}, {3, 6}}); return out;
        case '8': arc(1.95F, 4.5F, 1.5F, 1.45F, 0, 360), arc(1.95F, 1.55F, 1.85F, 1.55F, 0, 360); return out;
        case '9': arc(1.95F, 4.1F, 1.9F, 1.9F, 0, 360), out.push_back({{3.8F, 3.8F}, {2.7F, 1.1F}, {0.9F, 0}}); return out;
        case '&': arc(1.7F, 4.75F, 1.15F, 1.25F, -50, 230), arc(1.6F, 1.5F, 1.6F, 1.5F, 110, 380), out.push_back({{0.95F, 3.8F}, {4, 0}}); return out;
        default: break;
    }
    const auto found = drawn().find(c);
    if (found == drawn().end()) {
        return out;
    }
    std::vector<std::array<float, 2>> line;
    const std::string_view text = found->second;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == ' ') {
            out.push_back(std::move(line)), line.clear();
        } else if (i + 1 < text.size() && text[i + 1] != ' ') {
            line.push_back({static_cast<float>(text[i] - '0'), static_cast<float>(text[i + 1] - '0')});
            ++i;
        }
    }
    out.push_back(std::move(line));
    return out;
}
float field_of(char c) { return c == 'I' || c == '.' || c == '\'' || c == '!' ? 2.2F : c == ' ' ? 3.2F : c == 'M' || c == 'W' || c == 'O' || c == 'Q' || c == 'G' ? 5.9F : 5.3F; }

}  // namespace

float width_of(std::string_view text, float high, float spread) {
    float out = 0;
    for (const char c : text) {
        out += field_of(c) * spread;
    }
    return out * high / 6;
}

void write(Solid& to, Stuff stuff, const Front& f, std::string_view text, float high, float thick, float spread, float bold) {
    const float unit_ = high / 6, half = bold * high / 2;
    float x = -width_of(text, high, spread) / 2;
    for (const char c : text) {
        const float room = field_of(c) * spread * unit_, shift = x + (room - (field_of(c) - 1.3F) * unit_) / 2 - (c == 'I' || c == '.' || c == '\'' || c == '!' ? 1.55F * unit_ : 0);
        for (const auto& line : strokes_of(c)) {
            const std::size_t count = line.size();
            // Out of each point to both sides, mitred, so that a stroke has no gaps at its bends.
            std::vector<std::array<Vec3, 4>> rims;
            const bool closed = count > 2 && std::hypot(line.front()[0] - line.back()[0], line.front()[1] - line.back()[1]) < 0.01F;
            for (std::size_t i = 0; i < count; ++i) {
                const auto way = [&](std::size_t a, std::size_t b) {
                    const float dx = line[b][0] - line[a][0], dy = line[b][1] - line[a][1], l = std::max(std::hypot(dx, dy), 1e-6F);
                    return std::array{dx / l, dy / l};
                };
                const auto after = i + 1 < count ? way(i, i + 1) : closed ? way(0, 1) : way(i - 1, i), before = i > 0 ? way(i - 1, i) : closed ? way(count - 2, count - 1) : after;
                const std::array out{-(before[1] + after[1]), before[0] + after[0]};
                constexpr float kSharpest = 0.35F;
                const float by = half / std::max(1 + before[0] * after[0] + before[1] * after[1], kSharpest);
                const float px = shift + line[i][0] * unit_, py = line[i][1] * unit_;
                rims.push_back({f(px + out[0] * by, py + out[1] * by, thick), f(px - out[0] * by, py - out[1] * by, thick), f(px + out[0] * by, py + out[1] * by, 0), f(px - out[0] * by, py - out[1] * by, 0)});
            }
            for (std::size_t i = 0; i + 1 < rims.size(); ++i) {
                const auto &a = rims[i], &b = rims[i + 1];
                face(to, stuff, {a[1], b[1], b[0], a[0]});
                if (thick > 0) {
                    face(to, stuff, {a[0], b[0], b[2], a[2]}), face(to, stuff, {a[3], b[3], b[1], a[1]});
                }
            }
            if (thick > 0 && !closed && rims.size() > 1) {
                const auto &a = rims.front(), &b = rims.back();
                face(to, stuff, {a[3], a[1], a[0], a[2]}), face(to, stuff, {b[1], b[3], b[2], b[0]});
            }
        }
        x += room;
    }
}

std::string capitals(std::string_view name) {
    constexpr std::string_view kThere = "0123456789&.-'/!* ";
    // Letters with accents, two or three bytes each in UTF-8, that names of shops here have.
    constexpr std::array<std::pair<std::string_view, char>, 8> kPlain{{{"\u00e9", 'E'}, {"\u00e8", 'E'}, {"\u00f3", 'O'}, {"\u00f6", 'O'}, {"\u1edf", 'O'}, {"\u00e0", 'A'}, {"\u00fc", 'U'}, {"\u2019", '\''}}};
    std::string out;
    while (!name.empty()) {
        const auto plain = std::ranges::find_if(kPlain, [&](const auto& one) { return name.starts_with(one.first); });
        if (plain != kPlain.end()) {
            out += plain->second, name.remove_prefix(plain->first.size());
            continue;
        }
        const char c = name[0];
        if (c >= 'a' && c <= 'z') {
            out += static_cast<char>(c - 'a' + 'A');
        } else if ((c >= 'A' && c <= 'Z') || kThere.contains(c)) {
            out += c;
        }
        name.remove_prefix(1);
    }
    while (out.ends_with(' ')) {
        out.pop_back();
    }
    return out;
}

}  // namespace street
