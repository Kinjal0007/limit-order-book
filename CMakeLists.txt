cmake_minimum_required(VERSION 3.24)

project(limit_order_book LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

add_library(lob src/order_book.cpp src/price_level.cpp src/level2_reader.cpp src/level_book.cpp src/level_reconstructor.cpp src/replay.cpp src/rest_validation.cpp)
target_include_directories(lob PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(lob PRIVATE nlohmann_json::nlohmann_json)

enable_testing()
add_subdirectory(tests)

add_executable(lob_replay tools/replay.cpp)
target_link_libraries(lob_replay PRIVATE lob)

add_executable(lob_bench bench/lob_bench.cpp bench/workload.cpp)
target_link_libraries(lob_bench PRIVATE lob)
target_include_directories(lob_bench PRIVATE ${PROJECT_SOURCE_DIR}/bench)
