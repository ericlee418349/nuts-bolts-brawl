# Everything but main() lives in a library so the tests can link the game code too.
add_library(prosthetic_game STATIC
    blueprint/blueprint.cpp
    blueprint/blueprint_code.cpp
    bench/bench.cpp
    bot/bot.cpp
    bot/bot_design.cpp
    event/events.cpp
    event/ghosts.cpp
    fx/banter.cpp
    fx/fx.cpp
    fx/synth.cpp
    match/autopilot.cpp
    match/match.cpp
    parts/part_catalog.cpp
    rig/rig_spawn.cpp
    rig/rig_systems.cpp
    sandbox/arena.cpp
    replay/input_log.cpp
    sim/archetypes.cpp
    sim/balance.cpp
    sim/random_blueprint.cpp
    sim/trial.cpp
    sandbox/sandbox_level.cpp
    tuning/tuning.cpp
    view/arena_view.cpp
    view/banter_layer.cpp
    view/bench_overlay.cpp
    view/body_visual.cpp
    view/brief_view.cpp
    view/highlight_view.cpp
    view/click_zones.cpp
    view/craft.cpp
    view/draw2d.cpp
    view/font.cpp
    view/impact_layer.cpp
    view/labels.cpp
    view/match_view.cpp
    view/replay_screen.cpp
    view/rig_preview.cpp
    view/transition.cpp
    draw.cpp
    game_assets.cpp
    theme.cpp)
target_include_directories(prosthetic_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(prosthetic_game PUBLIC prosthetic_engine PRIVATE prosthetic_stb)
prosthetic_set_warnings(prosthetic_game)

set(PROSTHETIC_ASSET_DIR ${PROJECT_SOURCE_DIR}/assets)
file(GLOB PROSTHETIC_ASSET_FILES CONFIGURE_DEPENDS ${PROSTHETIC_ASSET_DIR}/*.json)

# The UI font, Iansui (OFL-1.1), downloaded from a pinned commit and checked by hash. Its
# licence ships next to it; the game reads fonts/ beside the executable (or in the iOS bundle).
set(PROSTHETIC_FONT_COMMIT 9d9a8e68bf1e138dd91e562eeff28d95bca33196)
set(PROSTHETIC_FONT_URL https://raw.githubusercontent.com/ButTaiwan/iansui/${PROSTHETIC_FONT_COMMIT})
set(PROSTHETIC_FONT_DIR ${CMAKE_BINARY_DIR}/fonts)
file(DOWNLOAD ${PROSTHETIC_FONT_URL}/fonts/ttf/Iansui-Regular.ttf ${PROSTHETIC_FONT_DIR}/Iansui-Regular.ttf
    EXPECTED_HASH SHA256=7f1aa62e9dcbf40d0ce41a5d3f1e5ea602e66c295778ac6fefb6b84d8ed08bd5
    TLS_VERIFY ON)
file(DOWNLOAD ${PROSTHETIC_FONT_URL}/OFL.txt ${PROSTHETIC_FONT_DIR}/OFL.txt
    EXPECTED_HASH SHA256=912ffe9248119b16385be59859bf709e0f221ca82a1bc89f5bac2a78ab0cb5ae
    TLS_VERIFY ON)
set(PROSTHETIC_FONT_FILES ${PROSTHETIC_FONT_DIR}/Iansui-Regular.ttf ${PROSTHETIC_FONT_DIR}/OFL.txt)

add_executable(prosthetic_olympics
    main.cpp
    app/audio_out.cpp
    app/cli_modes.cpp
    app/frame_capture.cpp
    app/game_screen.cpp
    app/screen_input.cpp
    app/window_loop.cpp
    ${PROSTHETIC_ASSET_FILES}
    ${PROSTHETIC_FONT_FILES})
target_link_libraries(prosthetic_olympics PRIVATE prosthetic_game)
prosthetic_set_warnings(prosthetic_olympics)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Data files ship inside the bundle: <app>/assets/*.json (SDL_GetBasePath is the bundle).
    set_source_files_properties(${PROSTHETIC_ASSET_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/assets)
    set_source_files_properties(${PROSTHETIC_FONT_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fonts)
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
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROSTHETIC_FONT_DIR} $<TARGET_FILE_DIR:prosthetic_olympics>/fonts
        VERBATIM)
endif()
