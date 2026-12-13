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
# where HTTP and JSON live.
add_library(fauxchange_api STATIC
  api/rest/http_server.cpp
  api/rest/router.cpp)
target_link_libraries(fauxchange_api
  PUBLIC fauxchange_common Boost::headers Threads::Threads
  PRIVATE fauxchange_warnings nlohmann_json::nlohmann_json)

# feed: reading a real exchange's public market data. TLS WebSocket and REST clients, the
# wire-format parser, config, and fixture files. This is where the feed's I/O lives.
add_library(fauxchange_feed STATIC
  feed/endpoints.cpp
  feed/feed_config.cpp
  feed/fixture.cpp
  feed/parse.cpp
  feed/rest_client/rest_client.cpp
  feed/tls.cpp
  feed/ws_client/ws_client.cpp)
target_link_libraries(fauxchange_feed
  PUBLIC fauxchange_common Boost::headers OpenSSL::SSL OpenSSL::Crypto Threads::Threads
  PRIVATE fauxchange_warnings nlohmann_json::nlohmann_json)

# The server binary. main.cpp only wires the libraries together.
add_executable(fauxchange main.cpp)
target_compile_definitions(fauxchange PRIVATE FAUXCHANGE_VERSION="${PROJECT_VERSION}")
target_link_libraries(fauxchange
  PRIVATE fauxchange_warnings fauxchange_api spdlog::spdlog)
