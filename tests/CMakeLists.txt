include(GoogleTest)

add_executable(sample_test sample_test.cpp)
target_include_directories(sample_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(sample_test PRIVATE GTest::gtest_main)
gtest_discover_tests(sample_test)

add_executable(types_test types_test.cpp)
target_include_directories(types_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(types_test PRIVATE GTest::gtest_main)
gtest_discover_tests(types_test)
