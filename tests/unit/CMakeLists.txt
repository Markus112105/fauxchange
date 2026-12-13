add_executable(unit_tests
  common/test_clock.cpp
  common/test_config.cpp
  common/test_fixed_point.cpp)

target_include_directories(unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# Lets tests open files from the repository, such as the example config.
target_compile_definitions(unit_tests PRIVATE FAUXCHANGE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(unit_tests
  PRIVATE fauxchange_warnings fauxchange_common Catch2::Catch2WithMain)

# Register every TEST_CASE with CTest, split by label:
#   ctest -LE engine   everything that must pass today
#   ctest -L engine    the engine specification, which fails until Phase 1 is implemented
include(Catch)
catch_discover_tests(unit_tests TEST_SPEC "~[engine]" PROPERTIES LABELS "unit")
catch_discover_tests(unit_tests TEST_SPEC "[engine]" PROPERTIES LABELS "engine")
