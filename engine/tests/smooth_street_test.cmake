# The street's shapes, without a card and without the map: the test draws a small map of its own.
include(${CMAKE_CURRENT_LIST_DIR}/../tools/smooth_street/street.cmake)
engine_test(smooth_street_test LINK engine_street)
