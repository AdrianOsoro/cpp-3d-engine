# The reader of glTF: a library, because the program and its test both need it.
if(NOT TARGET engine_gltf)
  add_library(engine_gltf ${CMAKE_CURRENT_LIST_DIR}/gltf.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_bones.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_maps.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_materials.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_nodes.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_numbers.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_pictures.cpp ${CMAKE_CURRENT_LIST_DIR}/bumps.cpp ${CMAKE_CURRENT_LIST_DIR}/cgltf.cpp ${CMAKE_CURRENT_LIST_DIR}/holes.cpp ${CMAKE_CURRENT_LIST_DIR}/picture.cpp)
  target_include_directories(engine_gltf SYSTEM PRIVATE ${CMAKE_CURRENT_LIST_DIR}/cgltf ${CMAKE_CURRENT_LIST_DIR}/stb)  # SYSTEM: its warnings are not ours to mend
  target_link_libraries(engine_gltf PUBLIC engine_core engine_render)
endif()
