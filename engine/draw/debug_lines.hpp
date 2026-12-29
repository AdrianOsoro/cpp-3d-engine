#pragma once

#include <vector>
#include <span>
#include <string_view>

#include "engine/base/maths.hpp"
#include "engine/draw/flat.hpp"

namespace engine
{
struct DebugLine {
	Place from;
	Place to;
	Colour colour;
	bool through_walls = false;
};

class DebugLines
{
      public:
	// Adds one line to the end of the list
	void line(const Place &from, const Place &to, const Colour colour,
		  bool through_walls = false)
	{
		lines_.push_back(DebugLine{ from, to, colour, through_walls });
	}

	// The twelve edges of an upright box, such as a section or a body
	void box(const Place &low, const Place &high, const Colour colour,
		 bool through_walls = false);

	// Three short lines that meet in one place, each `size` metres long
	void cross(const Place &middle, double size, const Colour colour,
		   bool through_walls = false);

	// Three circles, one round each axis
	void sphere(const Place &middle, double radius, const Colour colour,
		    bool through_walls = false);

	// The outlines of letters. They begin at `at`, the upper left corner,
	// and go along `right` and `up`, which are as long as one point of a
	// letter (a capital is seven high). With the camera's own right and up
	// they can be read from everywhere. '\n' begins a new line.
	void text(const Place &at, std::string_view words, const Vec3 &right,
		  const Vec3 &up, const Colour colour,
		  bool through_walls = false);

	// Empties the list for the next frame. Keeps memory for reuse
	void clear()
	{
		lines_.clear();
	}

	// Read-only view. Don't store it: it can dangle after the next line() call.
	std::span<const DebugLine> lines() const
	{
		return lines_;
	}

      private:
	std::vector<DebugLine> lines_;
};
} // namespace engine
