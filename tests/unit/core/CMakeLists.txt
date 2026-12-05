# Core unit tests

# deck_test
add_executable(deck_test deck_test.cpp)
target_link_libraries(deck_test gtest_main common core)
gtest_discover_tests(deck_test)

# hand_ranking_test
add_executable(hand_ranking_test hand_ranking_test.cpp)
target_link_libraries(hand_ranking_test gtest_main common core)
gtest_discover_tests(hand_ranking_test)

# betting_rules_test
add_executable(betting_rules_test betting_rules_test.cpp)
target_link_libraries(betting_rules_test gtest_main common core)
gtest_discover_tests(betting_rules_test)

# pot_test
add_executable(pot_test pot_test.cpp)
target_link_libraries(pot_test gtest_main common core)
gtest_discover_tests(pot_test)

# pot_side_pot_test
add_executable(pot_side_pot_test pot_side_pot_test.cpp)
target_link_libraries(pot_side_pot_test gtest_main common core)
gtest_discover_tests(pot_side_pot_test)

# min_raise_test
add_executable(min_raise_test min_raise_test.cpp)
target_link_libraries(min_raise_test gtest_main common core)
gtest_discover_tests(min_raise_test)

# min_raise_bug_test
add_executable(min_raise_bug_test min_raise_bug_test.cpp)
target_link_libraries(min_raise_bug_test gtest_main server_lib common core)
gtest_discover_tests(min_raise_bug_test)

# min_raise_documentation_test
add_executable(min_raise_documentation_test min_raise_documentation_test.cpp)
target_link_libraries(min_raise_documentation_test gtest_main common core)
gtest_discover_tests(min_raise_documentation_test)

# new_min_raise_test
add_executable(new_min_raise_test new_min_raise_test.cpp)
target_link_libraries(new_min_raise_test gtest_main common core server_lib)
gtest_discover_tests(new_min_raise_test)

# new_validate_action_test
add_executable(new_validate_action_test new_validate_action_test.cpp)
target_link_libraries(new_validate_action_test gtest_main common core server_lib)
gtest_discover_tests(new_validate_action_test)
