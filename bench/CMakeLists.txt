# The benchmark links the engine and nothing from the API layer: it measures matching, not HTTP.
add_executable(bench bench_main.cpp)

# Recorded in the benchmark's output, so every result states how it was built.
string(TOUPPER "${CMAKE_BUILD_TYPE}" _build_type_upper)
string(STRIP "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_${_build_type_upper}}" _bench_cxx_flags)
target_compile_definitions(bench PRIVATE
  FAUXCHANGE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
  FAUXCHANGE_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
  FAUXCHANGE_CXX_FLAGS="${_bench_cxx_flags}")

target_link_libraries(bench PRIVATE fauxchange_warnings fauxchange_engine)
