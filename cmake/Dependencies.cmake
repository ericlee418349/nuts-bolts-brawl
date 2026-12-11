include(FetchContent)

if(PROSTHETIC_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.7.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()

# SDL3 (static). Warnings are not applied to SDL targets; prosthetic_set_warnings is only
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
if(PROSTHETIC_BUILD_BENCH)
    FetchContent_Declare(
        nanobench
        GIT_REPOSITORY https://github.com/martinus/nanobench.git
        GIT_TAG v4.3.11
        GIT_SHALLOW TRUE
        SOURCE_SUBDIR do-not-add-subdirectory)
    FetchContent_MakeAvailable(nanobench)
endif()
