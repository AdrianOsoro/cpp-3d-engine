#include "engine/draw/debug_lines.hpp"

#include <array>
#include <cmath>
#include <numbers>

#include "engine/draw/letters.hpp"

namespace engine
{
namespace
{
Place moved(const Place &from, const Vec3 &by)
{
	return { from.x + static_cast<double>(by.x), from.y + static_cast<double>(by.y),
		 from.z + static_cast<double>(by.z) };
}
} // namespace

void DebugLines::box(const Place &low, const Place &high, const Colour colour,
		     bool through_walls)
{
	// Bit 0 of a corner's number says east, bit 1 up, bit 2 south
	const auto corner = [&](int number) {
		return Place{ (number & 1) != 0 ? high.x : low.x,
			      (number & 2) != 0 ? high.y : low.y,
			      (number & 4) != 0 ? high.z : low.z };
	};
	for (int from = 0; from < 8; ++from) {
		for (const int bit : { 1, 2, 4 }) {
			if ((from & bit) == 0) {
				line(corner(from), corner(from | bit), colour,
				     through_walls);
			}
		}
	}
}

void DebugLines::cross(const Place &middle, double size, const Colour colour,
		       bool through_walls)
{
	const double half = size / 2;
	line({ middle.x - half, middle.y, middle.z },
	     { middle.x + half, middle.y, middle.z }, colour, through_walls);
	line({ middle.x, middle.y - half, middle.z },
	     { middle.x, middle.y + half, middle.z }, colour, through_walls);
	line({ middle.x, middle.y, middle.z - half },
	     { middle.x, middle.y, middle.z + half }, colour, through_walls);
}

void DebugLines::sphere(const Place &middle, double radius, const Colour colour,
			bool through_walls)
{
	constexpr int kParts = 32; // of a circle
	const auto turned = [&](int part) {
		const double angle = 2 * std::numbers::pi * (part % kParts) / kParts;
		return std::array{ radius * std::cos(angle),
				   radius * std::sin(angle) };
	};
	for (int part = 0; part < kParts; ++part) {
		const auto [a, b] = turned(part);
		const auto [c, d] = turned(part + 1);
		const auto &[x, y, z] = middle;
		line({ x, y + a, z + b }, { x, y + c, z + d }, colour,
		     through_walls);
		line({ x + a, y, z + b }, { x + c, y, z + d }, colour,
		     through_walls);
		line({ x + a, y + b, z }, { x + c, y + d, z }, colour,
		     through_walls);
	}
}

void DebugLines::text(const Place &at, std::string_view words, const Vec3 &right,
		      const Vec3 &up, const Colour colour, bool through_walls)
{
	int x = 0, y = 0; // the letter's upper left corner, in points
	const auto edge = [&](int from_x, int from_y, int to_x, int to_y) {
		const auto point = [&](int px, int py) {
			return moved(at, right * static_cast<float>(x + px) -
						 up * static_cast<float>(y + py -
									 Letter::kAbove));
		};
		line(point(from_x, from_y), point(to_x, to_y), colour,
		     through_walls);
	};
	while (!words.empty()) {
		const char32_t sign = take_sign(words);
		if (sign == U'\n') {
			x = 0;
			y += kLineStep;
			continue;
		}
		const Letter letter = letter_of(sign);
		const auto dark = [&](int column, int row) {
			column += letter.first;
			return column >= 0 && column < Letter::kWide && row >= 0 &&
			       (letter.columns[static_cast<std::size_t>(column)] >>
					row &
				1) != 0;
		};
		// An edge runs wherever a dark point has a light neighbour, and
		// one line follows it for as long as it goes straight on
		for (int row = 0; row <= Letter::kRows; ++row) {
			for (int from = 0, to = 0; from < letter.width; from = to + 1) {
				to = from;
				while (to < letter.width &&
				       dark(to, row - 1) != dark(to, row)) {
					++to;
				}
				if (to > from) {
					edge(from, row, to, row);
				}
			}
		}
		for (int column = 0; column <= letter.width; ++column) {
			for (int from = 0, to = 0; from < Letter::kRows; from = to + 1) {
				to = from;
				while (to < Letter::kRows &&
				       dark(column - 1, to) != dark(column, to)) {
					++to;
				}
				if (to > from) {
					edge(column, from, column, to);
				}
			}
		}
		x += letter.width + 1;
	}
}
} // namespace engine
