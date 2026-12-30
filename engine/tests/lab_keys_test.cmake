file(GLOB lab_parts CONFIGURE_DEPENDS tools/lab/*.cpp)
engine_test(lab_keys_test LINK engine_rigid SOURCES ${lab_parts})
