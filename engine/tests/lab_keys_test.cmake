file(GLOB lab_parts CONFIGURE_DEPENDS tools/lab/*.cpp)
engine_test(lab_keys_test SOURCES ${lab_parts})
