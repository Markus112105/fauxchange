add_executable(unit_tests
  api/test_depth.cpp
  # GET /api/v3/depth on a server that holds seeded books (ticket 0001-depth). Every test
  # case in it goes through OrderBook::add() and OrderBook::depth() and carries the tag
  # [engine]. Both methods exist since 2026-12-28 for what these test cases need (see the
  # status in src/engine/order_book.hpp), and the test cases pass.
  api/test_depth_seeded.cpp
  api/test_http_server.cpp
  api/test_rest_router.cpp
  api/test_seed_orders.cpp
  common/test_clock.cpp
  common/test_config.cpp
  common/test_fixed_point.cpp
  # The engine specification. These fail until Phase 1 is implemented, except one test case
  # of test_resting_orders.cpp that needs only add() for resting orders and depth().
  engine/test_cancel.cpp
  engine/test_determinism.cpp
  engine/test_market_orders.cpp
  engine/test_matching.cpp
  engine/test_resting_orders.cpp
  engine/test_time_in_force.cpp
  feed/support/tls_test_server.cpp
  # The book-sync and verifier specification, and the tests of the driver that runs on top
  # of them. These fail until Phase V is implemented.
  feed/test_book_sync.cpp
  feed/test_feed_driver.cpp
  feed/test_invariants.cpp
  feed/test_reconcile.cpp
  feed/test_sync_state_machine.cpp
  feed/test_verifier_history.cpp
  feed/test_endpoints.cpp
  feed/test_feed_config.cpp
  feed/test_feed_plumbing.cpp
  feed/test_fixture.cpp
  feed/test_parse.cpp
  feed/test_rest_client.cpp
  feed/test_ws_client.cpp
  viewer/test_demo.cpp
  viewer/test_format.cpp
  viewer/test_ladder.cpp
  viewer/test_render.cpp
  viewer/test_smoke.cpp
  viewer/test_ui_state.cpp)

target_include_directories(unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(unit_tests PRIVATE
  # Lets tests open files from the repository, such as the example config.
  FAUXCHANGE_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
  # Makes a failed assertion on a std::optional print the value inside it.
  CATCH_CONFIG_ENABLE_OPTIONAL_STRINGMAKER)
target_link_libraries(unit_tests
  PRIVATE
    fauxchange_warnings
    fauxchange_common
    fauxchange_engine
    fauxchange_api
    fauxchange_feed
    fauxchange_viewer
    nlohmann_json::nlohmann_json
    Catch2::Catch2WithMain)

# Register every TEST_CASE with CTest, split by label:
#   ctest -LE "engine|feedspec"   everything that must pass today
#   ctest -L engine               the engine specification, which fails until Phase 1
#                                 except where it needs only add() for resting orders and
#                                 depth(), and the tests of other code that calls the engine
#                                 (tags [depth][engine]), which pass now that those two
#                                 methods exist
#   ctest -L feedspec             the book-sync and verifier specification and the driver
#                                 tests, which fail until Phase V
include(Catch)
catch_discover_tests(unit_tests TEST_SPEC "~[engine]~[feedspec]" PROPERTIES LABELS "unit")
catch_discover_tests(unit_tests TEST_SPEC "[engine]" PROPERTIES LABELS "engine")
catch_discover_tests(unit_tests TEST_SPEC "[feedspec]" PROPERTIES LABELS "feedspec")
