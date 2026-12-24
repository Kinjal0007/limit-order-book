# limit-order-book

A low-latency limit order book and matching engine in C++, with real market-data reconstruction and latency benchmarking.

## Requirements

- CMake 3.24 or newer
- A C++20 compiler (verified with AppleClang 16; other compilers are covered by CI once issue #37 lands)
- Git, because GoogleTest is downloaded automatically at configure time

## Build and test

From the project root:

```sh
cmake -B build                 # configure (Debug by default)
cmake --build build            # compile
ctest --test-dir build         # run the tests
```

For an optimized build, set the build type at configure time:

```sh
cmake -B build-rel -DCMAKE_BUILD_TYPE=Release
cmake --build build-rel
ctest --test-dir build-rel
```

The first configure downloads GoogleTest v1.15.2 into `build/_deps/`. Delete the `build/` directory to start clean.

## Project layout

- `include/`: public headers
- `src/`: implementation
- `tests/`: GoogleTest test sources, registered with CTest
- `CMakeLists.txt`: build configuration

## Contributing

Update the documentation in the same change as the code it describes.
