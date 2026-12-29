#include "engine/tools/lab/small_picture.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <fstream>
#include <stdexcept>

namespace lab {

namespace {

constexpr int kSquare = 4;

std::size_t place(const PlainPicture& picture, int x, int y) { return 3 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) + static_cast<std::size_t>(x)); }
std::size_t size_of(int width, int height) { return 3 * static_cast<std::size_t>(width) * static_cast<std::size_t>(height); }

}  // namespace

PlainPicture made_small(const PlainPicture& large) {
    PlainPicture small{large.width / kSquare, large.height / kSquare, {}};
    small.rgb.resize(size_of(small.width, small.height));
    for (int y = 0; y < small.height; ++y) {
        for (int x = 0; x < small.width; ++x) {
            for (std::size_t colour = 0; colour < 3; ++colour) {
                int sum = 0;
                for (int i = 0; i < kSquare * kSquare; ++i) {
                    sum += large.rgb[place(large, x * kSquare + i % kSquare, y * kSquare + i / kSquare) + colour];
                }
                small.rgb[place(small, x, y) + colour] = static_cast<std::uint8_t>((sum + kSquare * kSquare / 2) / (kSquare * kSquare));
            }
        }
    }
    return small;
}

std::string differences(const PlainPicture& now, const PlainPicture& approved) {
    if (now.width != approved.width || now.height != approved.height) {
        return std::format("it is {} x {}, not {} x {}", now.width, now.height, approved.width, approved.height);
    }
    int most = 0, all = 0;
    std::size_t where = 0;
    for (std::size_t i = 0; i < now.rgb.size(); ++i) {
        const int by = std::abs(now.rgb[i] - approved.rgb[i]);
        all += by;
        if (by > most) {
            most = by;
            where = i / 3;
        }
    }
    const double mean = static_cast<double>(all) / static_cast<double>(std::max<std::size_t>(now.rgb.size(), 1));
    if (most <= kPointMayDiffer && mean <= kMeanMayDiffer) {
        return {};
    }
    const std::size_t width = static_cast<std::size_t>(now.width);
    return std::format("the point {}, {} by {} of 255, and all points by {:.2f} on average", where % width, where / width, most, mean);
}

void save_ppm(const std::filesystem::path& file, const PlainPicture& picture) {
    std::ofstream out(file, std::ios::binary);
    out << "P6\n" << picture.width << ' ' << picture.height << "\n255\n" << std::string(picture.rgb.begin(), picture.rgb.end());
    if (!out.flush()) {
        throw std::runtime_error("cannot write " + file.string());
    }
}

PlainPicture load_ppm(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::string kind;
    PlainPicture picture;
    int most = 0;
    in >> kind >> picture.width >> picture.height >> most;
    if (!in || in.get() != '\n' || kind != "P6" || most != 255 || picture.width < 1 || picture.height < 1 || picture.width > 10000 || picture.height > 10000) {
        throw std::runtime_error("it cannot be read as a picture: " + file.string());
    }
    std::string bytes(size_of(picture.width, picture.height), '\0');
    if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("a picture that ends too soon: " + file.string());
    }
    picture.rgb.assign(bytes.begin(), bytes.end());
    return picture;
}

}  // namespace lab
