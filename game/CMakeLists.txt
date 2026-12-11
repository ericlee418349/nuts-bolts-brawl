# Everything but main() lives in a library so the tests can link the game code too.
add_library(prosthetic_game STATIC
    blueprint/blueprint.cpp
    bench/bench.cpp
    bot/bot.cpp
    event/events.cpp
    event/ghosts.cpp
    match/match.cpp
    parts/part_catalog.cpp
    rig/rig_spawn.cpp
    rig/rig_systems.cpp
    sandbox/arena.cpp
    replay/highlights.cpp
    replay/input_log.cpp
    replay/snapshot.cpp
    sim/archetypes.cpp
    sim/balance.cpp
    sim/random_blueprint.cpp
    sim/trial.cpp
    sandbox/sandbox_level.cpp
    tuning/tuning.cpp
    view/arena_view.cpp
    view/bench_overlay.cpp
    view/draw2d.cpp
    view/highlight_view.cpp
    view/match_view.cpp
    view/replay_screen.cpp
    draw.cpp
    game_assets.cpp
    theme.cpp)
target_include_directories(prosthetic_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(prosthetic_game PUBLIC prosthetic_engine)
prosthetic_set_warnings(prosthetic_game)

set(PROSTHETIC_ASSET_DIR ${PROJECT_SOURCE_DIR}/assets)
file(GLOB PROSTHETIC_ASSET_FILES CONFIGURE_DEPENDS ${PROSTHETIC_ASSET_DIR}/*.json)

add_executable(prosthetic_olympics main.cpp ${PROSTHETIC_ASSET_FILES})
target_link_libraries(prosthetic_olympics PRIVATE prosthetic_game)
prosthetic_set_warnings(prosthetic_olympics)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Data files ship inside the bundle: <app>/assets/*.json (SDL_GetBasePath is the bundle).
    set_source_files_properties(${PROSTHETIC_ASSET_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/assets)
    # An iOS app is a bundle with an Info.plist. SDL3 supplies the UIApplication entry point
    # through SDL_main.h, which main.cpp includes.
    set_target_properties(prosthetic_olympics PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER "${PROSTHETIC_IOS_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME "ProstheticOlympics"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
        MACOSX_BUNDLE_BUNDLE_VERSION "1"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${PROSTHETIC_IOS_BUNDLE_ID}"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2") # iPhone and iPad
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Development builds read the source tree's assets/ directly, so saving a file there
    # reloads it in the running game. A copy next to the executable serves packaged builds.
    target_compile_definitions(prosthetic_game PRIVATE PROSTHETIC_SOURCE_ASSET_DIR="${PROSTHETIC_ASSET_DIR}")
    add_custom_command(TARGET prosthetic_olympics POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROSTHETIC_ASSET_DIR} $<TARGET_FILE_DIR:prosthetic_olympics>/assets
        VERBATIM)
endif()
