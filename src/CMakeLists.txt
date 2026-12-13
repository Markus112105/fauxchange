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
