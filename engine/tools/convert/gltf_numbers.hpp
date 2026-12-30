// Lists of numbers in a glTF file, and the matrices that put its things in their places. Used by gltf.cpp and gltf_bones.cpp.
#pragma once

#include <cgltf.h>

#include <array>
#include <cstddef>
#include <vector>

#include "engine/base/maths.hpp"
#include "engine/tools/convert/gltf_materials.hpp"

namespace convert {

using engine::Vec3;

struct Matrix {  // three rows of four; doubles, because a chain of nodes is multiplied
    std::array<double, 12> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    Vec3 put(Vec3 at) const { return row([&](std::size_t r) { return m[r] * at.x + m[r + 1] * at.y + m[r + 2] * at.z + m[r + 3]; }); }
    Vec3 turned(Vec3 way) const { return row([&](std::size_t r) { return m[r] * way.x + m[r + 1] * way.y + m[r + 2] * way.z; }); }
    template <typename Of>
    static Vec3 row(Of of) { return {static_cast<float>(of(0)), static_cast<float>(of(4)), static_cast<float>(of(8))}; }
    double size() const {  // what it does to a volume; below 0 if it mirrors
        return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
    }
    Matrix for_normals() const {  // cofactors: right also for what is stretched
        return {{m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8], 0, m[2] * m[9] - m[1] * m[10], m[0] * m[10] - m[2] * m[8],
                 m[1] * m[8] - m[0] * m[9], 0, m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4], 0}};
    }
};
Matrix operator*(const Matrix& a, const Matrix& b);
Matrix inverse(const Matrix& a);  // of one whose size() is not 0
Matrix matrix_of(const std::array<float, 16>& columns);
Matrix local(const cgltf_node& node);  // where it stands, seen from the one it hangs from

// cgltf_validate() adds and multiplies numbers of the file without asking whether they fit, and then reads. So this comes first.
void must_lie_within(const cgltf_data& data);

// All of them as floats. `count`: how many there have to be.
template <std::size_t kNumbers>
std::vector<std::array<float, kNumbers>> floats(const cgltf_accessor& from, cgltf_type type, std::size_t count) {
    if (from.type != type || from.count != count || from.buffer_view == nullptr || from.buffer_view->buffer->data == nullptr) {
        refuse("a list of numbers does not fit its mesh");
    }
    std::vector<std::array<float, kNumbers>> out(count);
    for (std::size_t i = 0; i < count; ++i) {
        if (!cgltf_accessor_read_float(&from, i, out[i].data(), kNumbers)) {
            refuse("a list of numbers cannot be read");
        }
    }
    return out;
}

}  // namespace convert
