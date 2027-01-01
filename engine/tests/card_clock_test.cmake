# The clock asks for "libvulkan.so.1" and gets the one that has this name already: a small one of the test's own, so no graphics card is needed.
add_executable(engine_card_clock_test tests/card_clock_test.cpp)
add_library(engine_fake_vulkan MODULE tests/fake_vulkan.cpp)
target_link_options(engine_fake_vulkan PRIVATE -Wl,-soname,libvulkan.so.1)
target_include_directories(engine_card_clock_test PRIVATE ${ENGINE_ROOT})
target_link_libraries(engine_card_clock_test PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(engine_tests engine_card_clock_test engine_fake_vulkan engine_card_clock)
add_test(NAME engine_card_clock_test COMMAND engine_card_clock_test $<TARGET_FILE:engine_fake_vulkan> $<TARGET_FILE:engine_card_clock>)
set_tests_properties(engine_card_clock_test PROPERTIES LABELS engine_alone)
