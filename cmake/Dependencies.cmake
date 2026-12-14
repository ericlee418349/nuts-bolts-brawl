include(FetchContent)

if(NUTS_BOLTS_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()

# SDL3 (static). Warnings are not applied to SDL targets; nuts_bolts_set_warnings is only
# called on our own targets. SYSTEM makes SDL's include directories system includes, so SDL
# headers cannot trip -Werror -Wconversion -Wshadow in our code (CMake 3.25+).
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
# Headless Linux CI can pass -DSDL_UNIX_CONSOLE_BUILD=ON; it is intentionally not forced here.
FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.30
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(SDL3)

# Box2D v3 (C API, static). Its own options are switched off so only the library builds.
# SIMD stays on: determinism is promised per platform and build (spec 3.7), not across them.
set(BOX2D_SAMPLES OFF CACHE BOOL "" FORCE)
set(BOX2D_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BOX2D_DOCS OFF CACHE BOOL "" FORCE)
set(BOX2D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(BOX2D_VALIDATE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    box2d
    GIT_REPOSITORY https://github.com/erincatto/box2d.git
    GIT_TAG v3.2.0
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(box2d)
if(MSVC)
    target_compile_options(box2d PRIVATE /utf-8) # its sources contain UTF-8 comments
endif()

# nlohmann/json (header-only) for asset data files. The release tarball holds only the
# library, so it downloads far less than the full repository.
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
FetchContent_MakeAvailable(nlohmann_json)

# nanobench (header-only). SOURCE_SUBDIR points at a directory without a CMakeLists.txt so
# FetchContent only downloads the sources; bench/CMakeLists.txt adds the include path.
if(NUTS_BOLTS_BUILD_BENCH)
    FetchContent_Declare(
        nanobench
        GIT_REPOSITORY https://github.com/martinus/nanobench.git
        GIT_TAG v4.3.11
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR do-not-add-subdirectory)
    FetchContent_MakeAvailable(nanobench)
endif()

# stb_truetype (one header, public domain or MIT) rasterises the UI font. Only that file is
# downloaded, from a pinned commit, and checked by hash; its implementation is compiled once in
# nuts_bolts_stb, without our warning flags.
set(NUTS_BOLTS_STB_COMMIT 9f755b604db3492df2cbeb39bf84b81e3e3932e3)
set(NUTS_BOLTS_STB_DIR ${CMAKE_BINARY_DIR}/_deps/stb)
file(DOWNLOAD
    https://raw.githubusercontent.com/nothings/stb/${NUTS_BOLTS_STB_COMMIT}/stb_truetype.h
    ${NUTS_BOLTS_STB_DIR}/stb_truetype.h
    EXPECTED_HASH SHA256=428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f
    TLS_VERIFY ON)
add_library(nuts_bolts_stb STATIC ${PROJECT_SOURCE_DIR}/third_party/stb/stb_truetype.cpp)
target_include_directories(nuts_bolts_stb SYSTEM PUBLIC ${NUTS_BOLTS_STB_DIR})
