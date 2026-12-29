// Pictures that were once found right, kept small: each point is the mean of a square of the large one. So a moved edge or a changed
// light is noticed, but not the last digit of one point, which another driver may round otherwise.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace lab {

struct PlainPicture {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgb;  // three bytes a point, from the upper left
};

PlainPicture made_small(const PlainPicture& large);  // a quarter each way
// How they differ, or nothing if they are alike: no point by more than kPointMayDiffer of 255, and all together by little.
std::string differences(const PlainPicture& now, const PlainPicture& approved);
inline constexpr int kPointMayDiffer = 24;
inline constexpr double kMeanMayDiffer = 0.5;

void save_ppm(const std::filesystem::path& file, const PlainPicture& picture);  // both throw std::runtime_error
PlainPicture load_ppm(const std::filesystem::path& file);

}  // namespace lab
