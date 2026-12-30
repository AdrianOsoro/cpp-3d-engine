include(${CMAKE_CURRENT_LIST_DIR}/convert/convert.cmake)
add_executable(engine_convert ${CMAKE_CURRENT_LIST_DIR}/convert.cpp)
target_link_libraries(engine_convert PRIVATE engine_gltf)
