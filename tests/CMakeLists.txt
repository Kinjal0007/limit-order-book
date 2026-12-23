add_executable(sample_test sample_test.cpp)
target_include_directories(sample_test PRIVATE ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(sample_test PRIVATE GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(sample_test)
