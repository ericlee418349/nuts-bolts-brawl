cmake_minimum_required(VERSION 3.28)
project(ProstheticOlympics LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PROSTHETIC_BUILD_TESTS "Build unit tests" ON)
option(PROSTHETIC_BUILD_BENCH "Build benchmarks" ON)
option(PROSTHETIC_ENABLE_ASSERTS "Enable PROSTHETIC_ASSERT in all configurations" ON)
option(PROSTHETIC_ENABLE_ASAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer (non-MSVC)" OFF)
option(PROSTHETIC_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
set(PROSTHETIC_IOS_BUNDLE_ID "com.example.prostheticolympics" CACHE STRING "iOS bundle identifier (change to your own for signed device builds)")

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(CompilerWarnings)
include(Dependencies)

if(PROSTHETIC_ENABLE_ASAN AND NOT MSVC)
    # UBSan findings abort the process (no recovery) so they fail the test instead of only logging.
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(engine)
add_subdirectory(game)

option(PROSTHETIC_BUILD_TOOLS "Build the batch simulator and balance report" ON)
if(PROSTHETIC_BUILD_TOOLS AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_subdirectory(tools)
endif()

if(PROSTHETIC_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(PROSTHETIC_BUILD_BENCH AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/bench/CMakeLists.txt)
    add_subdirectory(bench)
endif()
