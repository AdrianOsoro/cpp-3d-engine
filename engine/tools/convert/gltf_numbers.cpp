#include "engine/tools/convert/gltf_numbers.hpp"

#include <cstdint>
#include <span>

namespace convert {

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix out;
    for (std::size_t r = 0; r < 12; r += 4) {
        for (std::size_t c = 0; c < 4; ++c) {
            out.m[r + c] = a.m[r] * b.m[c] + a.m[r + 1] * b.m[4 + c] + a.m[r + 2] * b.m[8 + c] + (c == 3 ? a.m[r + 3] : 0);
        }
    }
    return out;
}


Matrix inverse(const Matrix& a) {
    const double by = 1 / a.size();
    const Matrix c = a.for_normals();  // its cofactors; the inverse has them with rows and columns exchanged
    Matrix out;
    for (std::size_t r = 0; r < 3; ++r) {
        for (std::size_t k = 0; k < 3; ++k) {
            out.m[4 * r + k] = c.m[4 * k + r] * by;
        }
        out.m[4 * r + 3] = 0;
    }
    for (std::size_t r = 0; r < 12; r += 4) {
        out.m[r + 3] = -(out.m[r] * a.m[3] + out.m[r + 1] * a.m[7] + out.m[r + 2] * a.m[11]);
    }
    return out;
}

Matrix matrix_of(const std::array<float, 16>& columns) {
    Matrix out;
    for (std::size_t r = 0; r < 3; ++r) {
        for (std::size_t c = 0; c < 4; ++c) {
            out.m[4 * r + c] = columns[4 * c + r];
        }
    }
    return out;
}

Matrix local(const cgltf_node& node) {
    std::array<float, 16> own{};
    cgltf_node_transform_local(&node, own.data());
    return matrix_of(own);
}

void must_lie_within(const cgltf_data& data) {
    for (const cgltf_buffer_view& view : std::span(data.buffer_views, data.buffer_views_count)) {
        if (view.has_meshopt_compression) {
            refuse("it is packed with meshopt, which we do not read: export it without compression");
        }
        if (view.buffer == nullptr || view.offset > view.buffer->size || view.size > view.buffer->size - view.offset) {
            refuse("a part of its data lies outside of its data");
        }
    }
    for (const cgltf_accessor& numbers : std::span(data.accessors, data.accessors_count)) {
        if (numbers.is_sparse) {
            refuse("it has sparse data, which we do not read");
        }
        if (numbers.buffer_view == nullptr) {
            continue;  // whoever wants to read it is refused below
        }
        const std::size_t each = cgltf_calc_size(numbers.type, numbers.component_type), size = numbers.buffer_view->size;
        if (each == 0 || numbers.stride < each || numbers.offset > size || (numbers.count > 0 && (each > size - numbers.offset || (numbers.count - 1) > (size - numbers.offset - each) / numbers.stride))) {
            refuse("a list of numbers reaches beyond its data");
        }
        // glTF demands it, and cgltf reads as if it were so.
        const std::size_t wide = cgltf_component_size(numbers.component_type);
        const auto* const start = static_cast<const std::uint8_t*>(numbers.buffer_view->buffer->data);
        if (start == nullptr || numbers.stride % wide != 0 || reinterpret_cast<std::uintptr_t>(start + numbers.buffer_view->offset + numbers.offset) % wide != 0) {
            refuse("a list of numbers begins between two numbers");
        }
    }
}

}  // namespace convert
