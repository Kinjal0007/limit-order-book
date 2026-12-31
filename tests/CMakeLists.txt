include(GoogleTest)

add_executable(sample_test sample_test.cpp)
target_link_libraries(sample_test PRIVATE GTest::gtest_main)
gtest_discover_tests(sample_test)

add_executable(types_test types_test.cpp)
target_link_libraries(types_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(types_test)

add_executable(rest_validation_test rest_validation_test.cpp)
target_link_libraries(rest_validation_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(rest_validation_test)

add_executable(replay_harness_test replay_harness_test.cpp)
target_link_libraries(replay_harness_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(replay_harness_test)

add_executable(level_reconstructor_test level_reconstructor_test.cpp)
target_link_libraries(level_reconstructor_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(level_reconstructor_test)

add_executable(level_book_test level_book_test.cpp)
target_link_libraries(level_book_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(level_book_test)

add_executable(level2_reader_test level2_reader_test.cpp)
target_link_libraries(level2_reader_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(level2_reader_test)

add_executable(replay_test replay_test.cpp)
target_link_libraries(replay_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(replay_test)

add_executable(order_event_test order_event_test.cpp)
target_link_libraries(order_event_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(order_event_test)

add_executable(differential_test differential_test.cpp)
target_link_libraries(differential_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(differential_test)

add_executable(property_test property_test.cpp)
target_link_libraries(property_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(property_test)

add_executable(scenario_test scenario_test.cpp)
target_link_libraries(scenario_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(scenario_test)

add_executable(edge_cases_test edge_cases_test.cpp)
target_link_libraries(edge_cases_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(edge_cases_test)

add_executable(modify_test modify_test.cpp)
target_link_libraries(modify_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(modify_test)

add_executable(cancel_test cancel_test.cpp)
target_link_libraries(cancel_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(cancel_test)

add_executable(matching_test matching_test.cpp)
target_link_libraries(matching_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(matching_test)

add_executable(order_book_test order_book_test.cpp)
target_link_libraries(order_book_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(order_book_test)

add_executable(invariants_test invariants_test.cpp)
target_link_libraries(invariants_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(invariants_test)

add_executable(price_level_test price_level_test.cpp)
target_link_libraries(price_level_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(price_level_test)

add_test(NAME lob_replay_smoke
         COMMAND $<TARGET_FILE:lob_replay> ${PROJECT_SOURCE_DIR}/tests/data/session_small.jsonl)
set_tests_properties(lob_replay_smoke PROPERTIES PASS_REGULAR_EXPRESSION "applied: 3")

add_executable(histogram_test histogram_test.cpp)
target_include_directories(histogram_test PRIVATE ${PROJECT_SOURCE_DIR}/bench)
target_link_libraries(histogram_test PRIVATE GTest::gtest_main)
gtest_discover_tests(histogram_test)

add_test(NAME lob_bench_smoke
         COMMAND $<TARGET_FILE:lob_bench> --seconds 1 --warmup-seconds 0.2 --rate 50000)
set_tests_properties(lob_bench_smoke PROPERTIES PASS_REGULAR_EXPRESSION "p99.9")

add_executable(price_array_test price_array_test.cpp)
target_link_libraries(price_array_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(price_array_test)

add_executable(workload_test workload_test.cpp ${PROJECT_SOURCE_DIR}/bench/workload.cpp)
target_include_directories(workload_test PRIVATE ${PROJECT_SOURCE_DIR}/bench)
target_link_libraries(workload_test PRIVATE lob GTest::gtest_main)
gtest_discover_tests(workload_test)
