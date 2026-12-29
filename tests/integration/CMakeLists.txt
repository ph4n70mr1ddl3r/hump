# Integration tests

# websocket_connection_test
add_executable(websocket_connection_test websocket_connection_test.cpp)
target_link_libraries(websocket_connection_test gtest_main common core)
gtest_discover_tests(websocket_connection_test)

# full_hand_test
add_executable(full_hand_test full_hand_test.cpp)
target_link_libraries(full_hand_test gtest_main common core)
gtest_discover_tests(full_hand_test)

# bot_behavior_test
add_executable(bot_behavior_test bot_behavior_test.cpp)
target_link_libraries(bot_behavior_test gtest_main client_lib common core)
gtest_discover_tests(bot_behavior_test)

# disconnection_test
add_executable(disconnection_test disconnection_test.cpp)
target_link_libraries(disconnection_test gtest_main server_lib common core)
gtest_discover_tests(disconnection_test)

# stability_test (SC-001)
add_executable(stability_test stability_test.cpp)
target_link_libraries(stability_test gtest_main client_lib server_lib common core)
gtest_discover_tests(stability_test)

# chip_leak_test (SC-002)
add_executable(chip_leak_test chip_leak_test.cpp)
target_link_libraries(chip_leak_test gtest_main client_lib server_lib common core)
gtest_discover_tests(chip_leak_test)

# performance_test (SC-008)
add_executable(performance_test performance_test.cpp)
target_link_libraries(performance_test gtest_main client_lib server_lib common core)
gtest_discover_tests(performance_test)

# server_protocol_test
add_executable(server_protocol_test server_protocol_test.cpp)
target_link_libraries(server_protocol_test gtest_main server_lib common core)
gtest_discover_tests(server_protocol_test)
