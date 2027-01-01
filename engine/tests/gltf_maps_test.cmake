# Reads the small models in tests/models/materials.
include(${CMAKE_CURRENT_LIST_DIR}/../tools/convert/convert.cmake)
engine_test(gltf_maps_test PROJECT_DIR LINK engine_gltf)
