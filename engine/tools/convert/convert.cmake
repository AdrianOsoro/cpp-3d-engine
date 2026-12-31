# The reader of glTF: a library, because the program and its test both need it.
if(NOT TARGET engine_gltf)
  file(SHA256 ${CMAKE_CURRENT_LIST_DIR}/cgltf/cgltf.h cgltf_is)
  if(NOT cgltf_is STREQUAL "e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec")
    message(FATAL_ERROR "engine/tools/convert/cgltf/cgltf.h is not the released version 1.15")
  endif()
  file(SHA256 ${CMAKE_CURRENT_LIST_DIR}/stb/stb_image.h stb_is)
  if(NOT stb_is STREQUAL "dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020")
    message(FATAL_ERROR "engine/tools/convert/stb/stb_image.h is not version 2.34 as it was taken over")
  endif()
  add_library(engine_gltf ${CMAKE_CURRENT_LIST_DIR}/gltf.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_bones.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_materials.cpp ${CMAKE_CURRENT_LIST_DIR}/gltf_numbers.cpp ${CMAKE_CURRENT_LIST_DIR}/bumps.cpp ${CMAKE_CURRENT_LIST_DIR}/cgltf.cpp ${CMAKE_CURRENT_LIST_DIR}/holes.cpp ${CMAKE_CURRENT_LIST_DIR}/picture.cpp)
  target_include_directories(engine_gltf SYSTEM PRIVATE ${CMAKE_CURRENT_LIST_DIR}/cgltf ${CMAKE_CURRENT_LIST_DIR}/stb)  # SYSTEM: its warnings are not ours to mend
  target_link_libraries(engine_gltf PUBLIC engine)
endif()
