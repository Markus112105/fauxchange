# Each directory under src/ is one static library. The link lines below are the dependency
# rules from docs/DESIGN.md, enforced by the build: a target can only include what it links.

# common: fixed-point types, Clock, config. nlohmann/json is PRIVATE (config.cpp only), so
# JSON headers do not leak to anything that links fauxchange_common.
add_library(fauxchange_common STATIC
  common/clock.cpp
  common/config.cpp
  common/fixed_point.cpp)
target_include_directories(fauxchange_common PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(fauxchange_common
  PRIVATE fauxchange_warnings nlohmann_json::nlohmann_json)

# engine: order book and matching. Links fauxchange_common and nothing else, so the engine
# cannot include Boost, JSON, or logging headers even by accident.
add_library(fauxchange_engine STATIC
  engine/order_book.cpp)
target_link_libraries(fauxchange_engine
  PUBLIC fauxchange_common
  PRIVATE fauxchange_warnings)

# api: the Binance-compatible REST layer (WebSocket streams join it in Phase 3). This is
# where HTTP and JSON live. It links the engine for GET /api/v3/depth, which fills order books
# at start-up and reads them. The dependency runs one way: the engine includes nothing of the
# API layer.
add_library(fauxchange_api STATIC
  api/books.cpp
  api/rest/depth.cpp
  api/rest/http_server.cpp
  api/rest/router.cpp
  api/seed_orders.cpp)
target_link_libraries(fauxchange_api
  PUBLIC fauxchange_common fauxchange_engine Boost::headers Threads::Threads
  PRIVATE fauxchange_warnings nlohmann_json::nlohmann_json)

# feed_core: the local order book and its verifier. Pure logic with the same rule as the
# engine: it links fauxchange_common and nothing else, so it cannot do I/O, parse JSON, or
# include Boost even by accident. Written by a coding agent at the owner's request, and
# reserved for the owner (CLAUDE.md).
add_library(fauxchange_feed_core STATIC
  feed/book_sync/book_sync.cpp
  feed/verifier/history.cpp
  feed/verifier/invariants.cpp
  feed/verifier/reconcile.cpp
  feed/verifier/sync_state_machine.cpp)
target_link_libraries(fauxchange_feed_core
  PUBLIC fauxchange_common
  PRIVATE fauxchange_warnings)

# feed: reading a real exchange's public market data. TLS WebSocket and REST clients, the
# wire-format parser, config, and fixture files. This is where the feed's I/O lives.
add_library(fauxchange_feed STATIC
  feed/endpoints.cpp
  feed/feed_config.cpp
  feed/feed_driver.cpp
  feed/fixture.cpp
  feed/live_feed.cpp
  feed/parse.cpp
  feed/rest_client/rest_client.cpp
  feed/tls.cpp
  feed/ws_client/ws_client.cpp)
target_link_libraries(fauxchange_feed
  PUBLIC
    fauxchange_common
    fauxchange_feed_core
    Boost::headers
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
  PRIVATE fauxchange_warnings nlohmann_json::nlohmann_json)

# viewer: the terminal order-book viewer. Drawing and key handling live in a library so the
# unit tests can render frames off screen. viewer/demo is temporary: a placeholder book and a
# fixture replay for DEMO mode, from before the feed core was implemented.
add_library(fauxchange_viewer STATIC
  viewer/app.cpp
  viewer/demo/demo_replay.cpp
  viewer/demo/demo_source.cpp
  viewer/demo/placeholder_book.cpp
  viewer/format.cpp
  viewer/ladder.cpp
  viewer/render.cpp
  viewer/ui_state.cpp)
target_link_libraries(fauxchange_viewer
  PUBLIC fauxchange_feed ftxui::component ftxui::dom ftxui::screen
  PRIVATE fauxchange_warnings)

add_executable(viewer viewer/main.cpp)
target_link_libraries(viewer
  PRIVATE fauxchange_warnings fauxchange_viewer)

# The server binary. main.cpp only wires the libraries together.
add_executable(fauxchange main.cpp)
target_compile_definitions(fauxchange PRIVATE FAUXCHANGE_VERSION="${PROJECT_VERSION}")
target_link_libraries(fauxchange
  PRIVATE fauxchange_warnings fauxchange_api spdlog::spdlog)
