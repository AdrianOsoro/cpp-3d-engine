#include "engine/view/packed_picture.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

#include "engine/view/packed_blocks.hpp"

namespace engine {

namespace {

constexpr int kEdge = 4;  // of a block
constexpr std::size_t kNumbersOfPoint = 4;

std::size_t bytes_each(Packing packing) { return packing == Packing::one_number ? sizeof(blocks::NumberBlock) : sizeof(blocks::ColourBlock); }
std::size_t blocks_along(int points) { return static_cast<std::size_t>((points + kEdge - 1) / kEdge); }

void must_fit_together(std::span<const PictureView> sizes) {
    if (sizes.empty()) {
        throw std::invalid_argument("no picture to pack");
    }
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        must_fit(sizes[i].width, sizes[i].height, sizes[i].points.size());
        if (i > 0 && (sizes[i].width != std::max(1, sizes[i - 1].width / 2) || sizes[i].height != std::max(1, sizes[i - 1].height / 2))) {
            throw std::invalid_argument("size " + std::to_string(i) + " of a picture is not half as large as the one before it");
        }
    }
}
void must_be_a_number(int which) {
    if (which < 0 || which >= static_cast<int>(kNumbersOfPoint)) {
        throw std::invalid_argument("a point has the numbers 0 to 3, and not " + std::to_string(which));
    }
}

// Calls work(size, x, y, where its bytes begin) for each block of all sizes. A row of blocks is a job, and writes nothing but its own.
template <typename Work>
void for_each_block(std::span<const PackedSize> sizes, Packing packing, Jobs& jobs, const Work& work) {
    struct Row {
        std::size_t size, y;
    };
    std::vector<Row> rows;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        for (std::size_t y = 0; y < blocks_along(sizes[i].height); ++y) {
            rows.push_back({i, y});
        }
    }
    jobs.for_each(rows.size(), [&](std::size_t i) {
        const Row row = rows[i];
        const std::size_t across = blocks_along(sizes[row.size].width);
        for (std::size_t x = 0; x < across; ++x) {
            work(row.size, x, row.y, (row.y * across + x) * bytes_each(packing));
        }
    });
}

// Beyond the edge the last points go on: nobody sees them, and they make the block no harder to pack.
blocks::ColourPoints points_of(const PictureView& from, std::size_t block_x, std::size_t block_y) {
    blocks::ColourPoints out;
    const auto width = static_cast<std::size_t>(from.width), height = static_cast<std::size_t>(from.height);
    for (std::size_t i = 0; i < blocks::kPoints; ++i) {
        const std::size_t x = std::min(block_x * kEdge + i % kEdge, width - 1), y = std::min(block_y * kEdge + i / kEdge, height - 1);
        std::ranges::copy_n(from.points.begin() + static_cast<std::ptrdiff_t>((y * width + x) * kNumbersOfPoint), kNumbersOfPoint, out[i].begin());
    }
    return out;
}

template <typename PackBlock>
PackedPicture packed(std::span<const PictureView> sizes, Packing packing, Jobs& jobs, const PackBlock& pack_block) {
    must_fit_together(sizes);
    PackedPicture out{packing, {}};
    for (const PictureView& one : sizes) {
        out.sizes.push_back({one.width, one.height, std::vector<std::uint8_t>(packed_bytes(packing, one.width, one.height))});
    }
    for_each_block(out.sizes, packing, jobs, [&](std::size_t size, std::size_t x, std::size_t y, std::size_t at) {
        pack_block(points_of(sizes[size], x, y), out.sizes[size].blocks.begin() + static_cast<std::ptrdiff_t>(at));
    });
    return out;
}

blocks::NumberPoints only(const blocks::ColourPoints& points, int which) {
    blocks::NumberPoints out;
    for (std::size_t i = 0; i < blocks::kPoints; ++i) {
        out[i] = points[i][static_cast<std::size_t>(which)];
    }
    return out;
}

template <typename Block>
Block block_at(const std::vector<std::uint8_t>& bytes, std::size_t at) {
    Block out;
    std::ranges::copy_n(bytes.begin() + static_cast<std::ptrdiff_t>(at), static_cast<std::ptrdiff_t>(out.size()), out.begin());
    return out;
}

}  // namespace

std::size_t packed_bytes(Packing packing, int width, int height) { return blocks_along(width) * blocks_along(height) * bytes_each(packing); }

PackedPicture pack_colours(std::span<const PictureView> sizes, Jobs& jobs, PackedFor judge) {
    return packed(sizes, Packing::colours, jobs, [=](const blocks::ColourPoints& points, auto to) { std::ranges::copy(blocks::pack(points, judge), to); });
}
PackedPicture pack_two_numbers(std::span<const PictureView> sizes, int first, int second, Jobs& jobs) {
    must_be_a_number(first);
    must_be_a_number(second);
    return packed(sizes, Packing::two_numbers, jobs, [=](const blocks::ColourPoints& points, auto to) {
        std::ranges::copy(blocks::pack(only(points, second)), std::ranges::copy(blocks::pack(only(points, first)), to).out);
    });
}
PackedPicture pack_one_number(std::span<const PictureView> sizes, int which, Jobs& jobs) {
    must_be_a_number(which);
    return packed(sizes, Packing::one_number, jobs, [=](const blocks::ColourPoints& points, auto to) { std::ranges::copy(blocks::pack(only(points, which)), to); });
}

Image unpacked(const PackedSize& size, Packing packing, Jobs& jobs) {
    const auto width = static_cast<std::size_t>(std::max(size.width, 0)), height = static_cast<std::size_t>(std::max(size.height, 0));
    must_fit(size.width, size.height, width * height * kNumbersOfPoint);
    if (size.blocks.size() != packed_bytes(packing, size.width, size.height)) {
        throw std::invalid_argument("a packed picture has not as many blocks as its size says");
    }
    Image out{size.width, size.height, std::vector<std::uint8_t>(width * height * kNumbersOfPoint)};
    for_each_block({&size, 1}, packing, jobs, [&](std::size_t, std::size_t block_x, std::size_t block_y, std::size_t at) {
        blocks::ColourPoints points;
        if (packing == Packing::colours) {
            points = blocks::unpack(block_at<blocks::ColourBlock>(size.blocks, at));
        } else {
            const blocks::NumberPoints first = blocks::unpack(block_at<blocks::NumberBlock>(size.blocks, at));
            const blocks::NumberPoints second = packing == Packing::two_numbers ? blocks::unpack(block_at<blocks::NumberBlock>(size.blocks, at + sizeof(blocks::NumberBlock))) : blocks::NumberPoints{};
            for (std::size_t i = 0; i < blocks::kPoints; ++i) {
                points[i] = {first[i], second[i], 0, 255};
            }
        }
        for (std::size_t y = block_y * kEdge, i = 0; y < block_y * kEdge + kEdge; ++y) {
            for (std::size_t x = block_x * kEdge; x < block_x * kEdge + kEdge; ++x, ++i) {
                if (x < width && y < height) {
                    std::ranges::copy(points[i], out.rgba.begin() + static_cast<std::ptrdiff_t>((y * width + x) * kNumbersOfPoint));
                }
            }
        }
    });
    return out;
}

}  // namespace engine
