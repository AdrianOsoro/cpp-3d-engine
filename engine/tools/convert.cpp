// Makes a model for the engine from one in glTF 2.0: engine_convert MODEL.glb MODEL.shape
#include <cstddef>
#include <exception>
#include <print>

#include "engine/tools/convert/gltf.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::println(stderr, "engine_convert MODEL.glb MODEL.shape\nIt reads glTF 2.0, .glb or .gltf. In Blender: File, Export, glTF 2.0.");
        return 2;
    }
    try {
        const convert::Read read = convert::read_gltf(argv[1]);
        engine::save_shape_model(argv[2], read.model);
        std::size_t triangles = 0;
        for (const engine::ShapePart& part : read.model.parts) {
            triangles += part.shape.triangles.size() / 3;
        }
        std::println("{}: {} triangles in {} parts, {} pictures, {} reliefs", argv[2], triangles, read.model.parts.size(), read.model.pictures.size(), read.model.reliefs.size());
        for (const std::string& what : read.left_out) {
            std::println("left out: {}", what);
        }
    } catch (const std::exception& error) {
        std::println(stderr, "engine_convert: {}", error.what());
        return 1;
    }
}
