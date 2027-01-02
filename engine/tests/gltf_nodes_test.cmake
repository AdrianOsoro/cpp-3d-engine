# Reads the models in tests/models; and others, if one names them: then it says how many things each has, and how much room they take.
include(${CMAKE_CURRENT_LIST_DIR}/../tools/convert/convert.cmake)
engine_test(gltf_nodes_test PROJECT_DIR LINK engine_gltf)
