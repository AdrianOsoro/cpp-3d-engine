#pragma once

#include <vector>
#include <span>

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
