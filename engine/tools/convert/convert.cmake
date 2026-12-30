# The reader of glTF: a library, because the program and its test both need it.
if(NOT TARGET engine_gltf)
  file(SHA256 ${CMAKE_CURRENT_LIST_DIR}/cgltf/cgltf.h cgltf_is)
  if(NOT cgltf_is STREQUAL "e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec")
    message(FATAL_ERROR "engine/tools/convert/cgltf/cgltf.h is not the released version 1.15")
  endif()
  add_library(engine_gltf ${CMAKE_CURRENT_LIST_DIR}/gltf.cpp ${CMAKE_CURRENT_LIST_DIR}/cgltf.cpp)
  target_include_directories(engine_gltf SYSTEM PRIVATE ${CMAKE_CURRENT_LIST_DIR}/cgltf)  # SYSTEM: its warnings are not ours to mend
  target_link_libraries(engine_gltf PUBLIC engine)
endif()
