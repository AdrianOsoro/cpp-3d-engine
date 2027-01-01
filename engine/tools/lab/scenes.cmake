# All scenes of the lab, compiled once for the lab itself and for the tests that play them. As objects and not as a library: they enter themselves in the
# list (scene.hpp), nobody calls them by name, and from a library the linker would leave them out.
include_guard(GLOBAL)
file(GLOB lab_parts CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/*.cpp)
add_library(engine_lab_scenes OBJECT ${lab_parts})
target_link_libraries(engine_lab_scenes PUBLIC engine engine_rigid)

# The people that some of them show, made from their glTF as a game would do it.
set(people_in ${CMAKE_CURRENT_BINARY_DIR}/people)
file(GLOB people CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/people/*.glb)
foreach(person_from ${people})
  cmake_path(GET person_from STEM person)
  add_custom_command(OUTPUT ${people_in}/${person}.shape COMMAND ${CMAKE_COMMAND} -E make_directory ${people_in}
    COMMAND engine_convert ${person_from} ${people_in}/${person}.shape DEPENDS engine_convert ${person_from} VERBATIM)
  target_sources(engine_lab_scenes PRIVATE ${people_in}/${person}.shape)
endforeach()
target_compile_definitions(engine_lab_scenes PRIVATE LAB_PEOPLE="${people_in}")
