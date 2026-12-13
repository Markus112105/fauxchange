# Third-party dependencies.
#
# Boost (Asio, Beast) and OpenSSL come from the system package manager; Boost is used
# header-only. Everything else is fetched at configure time, pinned to a release archive by
# SHA-256 so a moved tag cannot change what gets built.

include(FetchContent)

if(POLICY CMP0135)
  # Give extracted archive files the extraction time, so rebuilds trigger when a pin changes.
  cmake_policy(SET CMP0135 NEW)
endif()

# Config mode finds the BoostConfig.cmake that Boost itself installs. It keeps working on
# CMake 3.30+, where the old FindBoost module is deprecated. Module mode is the fallback for
# systems whose Boost package ships without CMake config files.
find_package(Boost 1.83 CONFIG QUIET)
if(NOT Boost_FOUND)
  find_package(Boost 1.83 REQUIRED)
endif()
message(STATUS "Boost ${Boost_VERSION} (headers: ${Boost_INCLUDE_DIRS})")
find_package(Threads REQUIRED)

# OpenSSL provides TLS for the feed clients (src/feed). Homebrew does not always link it into
# a default search path, so ask brew where it is when CMake cannot find it unaided.
find_package(OpenSSL 3.0 QUIET)
if(NOT OpenSSL_FOUND AND APPLE AND NOT OPENSSL_ROOT_DIR)
  execute_process(
    COMMAND brew --prefix openssl
    OUTPUT_VARIABLE _brew_openssl
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE _brew_result)
  if(_brew_result EQUAL 0 AND EXISTS "${_brew_openssl}")
    set(OPENSSL_ROOT_DIR "${_brew_openssl}")
  endif()
endif()
find_package(OpenSSL 3.0 REQUIRED)
message(STATUS "OpenSSL ${OPENSSL_VERSION} (headers: ${OPENSSL_INCLUDE_DIR})")

FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)

FetchContent_Declare(
  spdlog
  URL https://github.com/gabime/spdlog/archive/refs/tags/v1.17.0.tar.gz
  URL_HASH SHA256=d8862955c6d74e5846b3f580b1605d2428b11d97a410d86e2fb13e857cd3a744)

FetchContent_Declare(
  Catch2
  URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
  URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d)

# The terminal UI library for src/viewer.
FetchContent_Declare(
  ftxui
  URL https://github.com/ArthurSonzogni/FTXUI/archive/refs/tags/v7.0.3.tar.gz
  URL_HASH SHA256=e7c62ffe19009759821b4f0f8df7f2a6fb83784c3a9f1477d81f56d3ee723c88)

set(JSON_Install OFF CACHE INTERNAL "")
set(SPDLOG_INSTALL OFF CACHE INTERNAL "")
set(FTXUI_ENABLE_INSTALL OFF CACHE INTERNAL "")
set(FTXUI_QUIET ON CACHE INTERNAL "")

FetchContent_MakeAvailable(nlohmann_json spdlog ftxui)

if(FAUXCHANGE_BUILD_TESTS)
  FetchContent_MakeAvailable(Catch2)
  # Provides catch_discover_tests().
  list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

# Treat fetched headers as system headers so our warning flags do not fire inside them.
# (FetchContent's own SYSTEM keyword needs CMake 3.25; this works from 3.20.)
function(fauxchange_mark_system target)
  if(TARGET ${target})
    get_target_property(_includes ${target} INTERFACE_INCLUDE_DIRECTORIES)
    if(_includes)
      set_target_properties(${target} PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_includes}")
    endif()
  endif()
endfunction()

fauxchange_mark_system(nlohmann_json)
fauxchange_mark_system(spdlog)
fauxchange_mark_system(Catch2)
fauxchange_mark_system(Catch2WithMain)
# FTXUI's targets are named screen, dom and component; ftxui::* are aliases for them.
fauxchange_mark_system(screen)
fauxchange_mark_system(dom)
fauxchange_mark_system(component)
