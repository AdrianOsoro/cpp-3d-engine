// Linked into engine_view_model beside all its own files, this makes the program that view_model_test.cmake needs: one with something of engine/voxel in it.
#include <vector>

#include "engine/voxel/looks.hpp"

std::size_t a_stranger() { return engine::far_looks(std::vector<engine::Look>(1)).size(); }
