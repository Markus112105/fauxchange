cmake_minimum_required(VERSION 3.20)

# List each static library once on the link line. Without this, Apple's linker warns about
# duplicates whenever two of our libraries share a dependency. (CMake 3.29+; must precede project().)
if(POLICY CMP0156)
  cmake_policy(SET CMP0156 NEW)
endif()

project(
  fauxchange
  VERSION 0.0.1
  DESCRIPTION "Local mock crypto exchange with a Binance-compatible Spot API"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Benchmarks are only meaningful with optimizations, so Release is the default.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(FAUXCHANGE_BUILD_TESTS "Build the unit_tests target" ON)
option(FAUXCHANGE_BUILD_BENCH "Build the bench target" ON)
option(FAUXCHANGE_SANITIZE "Build everything with AddressSanitizer and UBSan" OFF)
option(FAUXCHANGE_WERROR "Treat warnings in fauxchange sources as errors" OFF)

# All executables land in <build>/bin so paths are the same on every generator.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# Sanitizer flags are global on purpose: the fetched dependencies must be instrumented too,
# otherwise ASan reports false container overflows when std::string or std::vector objects
# cross between instrumented and uninstrumented code.
if(FAUXCHANGE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

include(cmake/Dependencies.cmake)

# Warning flags apply to fauxchange targets only, never to third-party code.
add_library(fauxchange_warnings INTERFACE)
target_compile_options(fauxchange_warnings INTERFACE -Wall -Wextra -Wpedantic)
if(FAUXCHANGE_WERROR)
  target_compile_options(fauxchange_warnings INTERFACE -Werror)
endif()

add_subdirectory(src)
add_subdirectory(tools/capture)

if(FAUXCHANGE_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests/unit)
  # GCC's -Wmaybe-uninitialized is a guess made after inlining. GCC 15.2 (CI, Ubuntu 26.04)
  # makes it twice in this one file: once inside Boost.Beast (websocket/detail/mask.ipp),
  # which is not fauxchange's code, and once for the unnamed awaitable that async_accept
  # returns to a co_await. In this file only, and with GCC only, the warning is printed
  # without stopping a -Werror build. In every other file it still stops the build.
  if(FAUXCHANGE_WERROR AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set_source_files_properties(
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/feed/support/tls_test_server.cpp"
      TARGET_DIRECTORY unit_tests
      PROPERTIES COMPILE_OPTIONS "-Wno-error=maybe-uninitialized")
  endif()
endif()

if(FAUXCHANGE_BUILD_BENCH)
  add_subdirectory(bench)
endif()
