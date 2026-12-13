add_executable(unit_tests
  api/test_http_server.cpp
  api/test_rest_router.cpp
  common/test_clock.cpp
  common/test_config.cpp
  common/test_fixed_point.cpp
  # The engine specification. These fail until Phase 1 is implemented.
  engine/test_cancel.cpp
  engine/test_determinism.cpp
  engine/test_market_orders.cpp
  engine/test_matching.cpp
  engine/test_resting_orders.cpp
  engine/test_time_in_force.cpp
  feed/support/tls_test_server.cpp
  feed/test_endpoints.cpp
  feed/test_feed_config.cpp
  feed/test_feed_plumbing.cpp
  feed/test_fixture.cpp
  feed/test_parse.cpp
  feed/test_rest_client.cpp
  feed/test_ws_client.cpp)

target_include_directories(unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
# Lets tests open files from the repository, such as the example config.
target_compile_definitions(unit_tests PRIVATE FAUXCHANGE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(unit_tests
  PRIVATE
    fauxchange_warnings
    fauxchange_common
    fauxchange_engine
    fauxchange_api
    fauxchange_feed
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain)

# Register every TEST_CASE with CTest, split by label:
#   ctest -LE engine   everything that must pass today
#   ctest -L engine    the engine specification, which fails until Phase 1 is implemented
include(Catch)
catch_discover_tests(unit_tests TEST_SPEC "~[engine]" PROPERTIES LABELS "unit")
catch_discover_tests(unit_tests TEST_SPEC "[engine]" PROPERTIES LABELS "engine")
