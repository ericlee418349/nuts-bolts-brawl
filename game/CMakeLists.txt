# Everything but main() lives in a library so the tests can link the game code too.
add_library(nuts_bolts_game STATIC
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
target_include_directories(nuts_bolts_game PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nuts_bolts_game PUBLIC nuts_bolts_engine PRIVATE nuts_bolts_stb)
nuts_bolts_set_warnings(nuts_bolts_game)

set(NUTS_BOLTS_ASSET_DIR ${PROJECT_SOURCE_DIR}/assets)
file(GLOB NUTS_BOLTS_ASSET_FILES CONFIGURE_DEPENDS ${NUTS_BOLTS_ASSET_DIR}/*.json)

# The UI font, Iansui (OFL-1.1), downloaded from a pinned commit and checked by hash. Its
# licence ships next to it; the game reads fonts/ beside the executable (or in the iOS bundle).
set(NUTS_BOLTS_FONT_COMMIT 9d9a8e68bf1e138dd91e562eeff28d95bca33196)
set(NUTS_BOLTS_FONT_URL https://raw.githubusercontent.com/ButTaiwan/iansui/${NUTS_BOLTS_FONT_COMMIT})
set(NUTS_BOLTS_FONT_DIR ${CMAKE_BINARY_DIR}/fonts)
file(DOWNLOAD ${NUTS_BOLTS_FONT_URL}/fonts/ttf/Iansui-Regular.ttf ${NUTS_BOLTS_FONT_DIR}/Iansui-Regular.ttf
    EXPECTED_HASH SHA256=7f1aa62e9dcbf40d0ce41a5d3f1e5ea602e66c295778ac6fefb6b84d8ed08bd5
    TLS_VERIFY ON)
file(DOWNLOAD ${NUTS_BOLTS_FONT_URL}/OFL.txt ${NUTS_BOLTS_FONT_DIR}/OFL.txt
    EXPECTED_HASH SHA256=912ffe9248119b16385be59859bf709e0f221ca82a1bc89f5bac2a78ab0cb5ae
    TLS_VERIFY ON)
set(NUTS_BOLTS_FONT_FILES ${NUTS_BOLTS_FONT_DIR}/Iansui-Regular.ttf ${NUTS_BOLTS_FONT_DIR}/OFL.txt)

add_executable(nuts_bolts
    main.cpp
    app/audio_out.cpp
    app/cli_modes.cpp
    app/frame_capture.cpp
    app/game_screen.cpp
    app/screen_input.cpp
    app/window_loop.cpp
    ${NUTS_BOLTS_ASSET_FILES}
    ${NUTS_BOLTS_FONT_FILES})
target_link_libraries(nuts_bolts PRIVATE nuts_bolts_game)
nuts_bolts_set_warnings(nuts_bolts)

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Data files ship inside the bundle: <app>/assets/*.json (SDL_GetBasePath is the bundle).
    set_source_files_properties(${NUTS_BOLTS_ASSET_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/assets)
    set_source_files_properties(${NUTS_BOLTS_FONT_FILES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fonts)
    # An iOS app is a bundle with an Info.plist. SDL3 supplies the UIApplication entry point
    # through SDL_main.h, which main.cpp includes.
    set_target_properties(nuts_bolts PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in
        MACOSX_BUNDLE_GUI_IDENTIFIER "${NUTS_BOLTS_IOS_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_NAME "NutsBolts"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1.0"
        MACOSX_BUNDLE_BUNDLE_VERSION "1"
        XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${NUTS_BOLTS_IOS_BUNDLE_ID}"
        XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2") # iPhone and iPad
endif()

if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Development builds read the source tree's assets/ directly, so saving a file there
    # reloads it in the running game. A copy next to the executable serves packaged builds.
    target_compile_definitions(nuts_bolts_game PRIVATE NUTS_BOLTS_SOURCE_ASSET_DIR="${NUTS_BOLTS_ASSET_DIR}")
    add_custom_command(TARGET nuts_bolts POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${NUTS_BOLTS_ASSET_DIR} $<TARGET_FILE_DIR:nuts_bolts>/assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${NUTS_BOLTS_FONT_DIR} $<TARGET_FILE_DIR:nuts_bolts>/fonts
        VERBATIM)
endif()
