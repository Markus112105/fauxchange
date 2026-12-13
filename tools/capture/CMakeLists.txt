# capture: records public market data to a fixture file. It connects to a real exchange, so it
# is built with everything else but only ever run by hand.
add_executable(capture main.cpp)
target_link_libraries(capture PRIVATE fauxchange_warnings fauxchange_feed)
