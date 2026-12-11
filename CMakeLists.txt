cmake_minimum_required(VERSION 3.28)
project(ProstheticOlympics LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PO_BUILD_TESTS "Build unit tests" ON)
option(PO_BUILD_BENCH "Build benchmarks" ON)
option(PO_ENABLE_ASSERTS "Enable PO_ASSERT in all configurations" ON)
option(PO_ENABLE_ASAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer (non-MSVC)" OFF)
option(PO_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
set(PO_IOS_BUNDLE_ID "com.example.prostheticolympics" CACHE STRING "iOS bundle identifier (change to your own for signed device builds)")

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(CompilerWarnings)
include(Dependencies)

if(PO_ENABLE_ASAN AND NOT MSVC)
    # UBSan findings abort the process (no recovery) so they fail the test instead of only logging.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(engine)
add_subdirectory(game)

if(PO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(PO_BUILD_BENCH AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/bench/CMakeLists.txt)
    add_subdirectory(bench)
endif()
