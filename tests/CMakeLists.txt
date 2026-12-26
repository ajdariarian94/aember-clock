find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(aember-clock-unittest test_clock.cpp)
set_target_properties(aember-clock-unittest PROPERTIES AUTOMOC ON)
target_link_libraries(aember-clock-unittest PRIVATE aember-clock-lib Qt6::Test)
target_compile_definitions(
  aember-clock-unittest
  PRIVATE AEMBER_CLOCK_FONT_DIR="${CMAKE_SOURCE_DIR}/assets/fonts")
add_test(NAME aember-clock-unittest COMMAND aember-clock-unittest)
