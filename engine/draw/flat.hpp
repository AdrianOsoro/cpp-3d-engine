// What lies flat on top of a picture: boxes of one colour, and text, which is made of such boxes. Menus and numbers are put
// together here, without knowing who draws them: the graphics card (CardPainter::put_on_top) or, in tests, paint().
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace engine {

struct Colour {
    std::uint8_t red = 0, green = 0, blue = 0, opacity = 255;
    friend bool operator==(const Colour&, const Colour&) = default;
};

struct FlatBox {  // 12 bytes, read as they are by flat.vert. In pixels, from the upper left corner of the picture
    std::int16_t x = 0, y = 0, width = 0, height = 0;
    Colour colour;
    friend bool operator==(const FlatBox&, const FlatBox&) = default;
};
static_assert(sizeof(FlatBox) == 12);

class Flat {
public:
    void clear() { boxes_.clear(); }
    void box(int x, int y, int width, int height, Colour colour);
    void frame(int x, int y, int width, int height, int thick, Colour colour);  // the edges of a box, inside it
    // `size` is the width of one point of a letter, in pixels; y is the top of a capital letter. The text is UTF-8, and '\n'
    // begins a new line. The shadow makes it readable on every ground.
    void text(int x, int y, int size, std::string_view text, Colour colour, bool shadow = true);
    std::span<const FlatBox> boxes() const { return boxes_; }

private:
    std::vector<FlatBox> boxes_;
};

int text_width(std::string_view text, int size);  // of the longest line
int text_height(std::string_view text, int size);  // from the top of the first line's capitals to the foot of the last
inline constexpr int kLineStep = 12;               // points from one line to the next

// Draws all boxes in their order over a picture of three bytes a pixel.
void paint(std::span<const FlatBox> boxes, std::span<std::uint8_t> rgb, int width, int height);

}  // namespace engine
