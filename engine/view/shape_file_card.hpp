// The sections of a .shape file that a model could do without, and that are there so that whoever loads it has less to do and less to keep. Only for shape_file.cpp.
#pragma once

#include "engine/base/bytes.hpp"
#include "engine/view/shape_file.hpp"

namespace engine {

bool has_packed_pictures(const ShapeModel& model);
void put_packed_pictures(ByteWriter& to, const ShapeModel& model);
void take_packed_pictures(ByteReader& from, ShapeModel& model);  // after the pictures, reliefs and numbers. Throws std::runtime_error

// The simpler levels of one part, and of which shape they have to be.
void put_levels(ByteWriter& to, const ShapeLevels& levels);
void take_levels(ByteReader& from, ShapeLevels& levels);

}  // namespace engine
