// Makes a model for the engine from one in glTF 2.0: engine_convert MODEL.glb MODEL.shape
#include <cstddef>
#include <exception>
#include <print>

#include "engine/base/jobs.hpp"
#include "engine/render/levels_of_detail.hpp"
#include "engine/tools/convert/gltf.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::println(stderr, "engine_convert MODEL.glb MODEL.shape\nIt reads glTF 2.0, .glb or .gltf. In Blender: File, Export, glTF 2.0.");
        return 2;
    }
    try {
        convert::Read read = convert::read_gltf(argv[1]);
        engine::Jobs jobs;
        engine::pack_pictures(read.model, jobs);
        engine::order_triangles(read.model);
        engine::add_levels(read.model, jobs);
        engine::save_shape_model(argv[2], read.model);
        std::size_t triangles = 0;
        for (const engine::ShapePart& part : read.model.parts) {
            triangles += part.shape.triangles.size() / 3;
        }
        std::println("{}: {} triangles in {} parts, {} pictures, {} reliefs", argv[2], triangles, read.model.parts.size(), read.model.pictures.size(), read.model.reliefs.size());
        if (!read.model.skeleton.bones.empty()) {
            std::println("{} bones", read.model.skeleton.bones.size());
        }
        for (const engine::Clip& clip : read.model.clips) {
            std::println("movement '{}': {:.2f} s, {} KB, at most {:.2f} mm off", clip.name(), clip.seconds(), clip.bytes() / 1024 + 1, clip.off() * 1000);
        }
        std::println("{} things, {} meshes", read.model.nodes.size(), read.model.meshes.size());
        for (const std::string& what : read.drawn_otherwise) {
            std::println("kept, but drawn otherwise: {}", what);
        }
        for (const std::string& what : read.left_out) {
            std::println("left out: {}", what);
        }
    } catch (const std::exception& error) {
        std::println(stderr, "engine_convert: {}", error.what());
        return 1;
    }
}
