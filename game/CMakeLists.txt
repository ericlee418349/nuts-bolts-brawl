# One library per layer. data/, simulation/ and flow/ are include roots, so a header is named by its
# module ("rig/rig_components.hpp") and only a target that links the layer can find it. The other
# layers are named by their folder ("view/craft.hpp"). tests/architecture checks the directions.

# Numbers and designs: tuning, part catalogue, blueprints, theme.
add_library(nuts_bolts_data STATIC
    data/blueprint/archetypes.cpp
    data/blueprint/blueprint.cpp
    data/blueprint/blueprint_code.cpp
    data/blueprint/starter_blueprint.cpp
    data/parts/part_catalog.cpp
    data/theme.cpp
    data/tuning/tuning.cpp)
target_include_directories(nuts_bolts_data PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/data)
target_link_libraries(nuts_bolts_data PUBLIC nuts_bolts_engine)
nuts_bolts_set_warnings(nuts_bolts_data)

# What one arena tick does; arena/ puts the other modules together.
add_library(nuts_bolts_simulation STATIC
    simulation/arena/arena.cpp
    simulation/arena/event_arena.cpp
    simulation/arena/replay_arena.cpp
    simulation/arena/simulation_startup.cpp
    simulation/bot/bot.cpp
    simulation/bot/bot_claws.cpp
    simulation/bot/bot_design.cpp
    simulation/bot/bot_ghost.cpp
    simulation/bot/bot_goals.cpp
    simulation/bot/bot_move.cpp
    simulation/bot/bot_parts.cpp
    simulation/event/events.cpp
    simulation/event/event_components.cpp
    simulation/event/event_hash.cpp
    simulation/event/ghosts.cpp
    simulation/event/level_builder.cpp
    simulation/event/rules/bridge.cpp
    simulation/event/rules/heist.cpp
    simulation/event/rules/hill.cpp
    simulation/event/rules/lives.cpp
    simulation/event/rules/race.cpp
    simulation/event/rules/ring.cpp
    simulation/event/rules/sumo.cpp
    simulation/event/systems/event_clock.cpp
    simulation/event/systems/event_life.cpp
    simulation/event/systems/event_rules.cpp
    simulation/event/systems/hazard_motion.cpp
    simulation/event/systems/wind.cpp
    simulation/level/level_components.cpp
    simulation/replay/input_log.cpp
    simulation/replay/state_hash.cpp
    simulation/rig/game_events.cpp
    simulation/rig/rig_assembly.cpp
    simulation/rig/rig_components.cpp
    simulation/rig/rig_hash.cpp
    simulation/rig/rig_spawn.cpp
    simulation/rig/rig_util.cpp
    simulation/rig/systems/begin_tick.cpp
    simulation/rig/systems/break.cpp
    simulation/rig/systems/cleanup.cpp
    simulation/rig/systems/grip.cpp
    simulation/rig/systems/hit_accumulate.cpp
    simulation/rig/systems/horn_blast.cpp
    simulation/rig/systems/magnet_pull.cpp
    simulation/rig/systems/part_drive.cpp
    simulation/rig/systems/pickup.cpp
    simulation/rig/systems/rig_ground.cpp
    simulation/rig/systems/rig_move.cpp
    simulation/rig/systems/suction.cpp
    simulation/rig/systems/tape.cpp
    simulation/sandbox/sandbox_level.cpp)
target_include_directories(nuts_bolts_simulation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/simulation)
target_link_libraries(nuts_bolts_simulation PUBLIC nuts_bolts_data)
nuts_bolts_set_warnings(nuts_bolts_simulation)

# The match around the arenas: build bench, phases, market, awards.
add_library(nuts_bolts_flow STATIC
    flow/bench/bench.cpp
    flow/match/autopilot.cpp
    flow/match/awards.cpp
    flow/match/bot_seats.cpp
    flow/match/brief.cpp
    flow/match/design_note.cpp
    flow/match/feed_systems.cpp
    flow/match/headless_match.cpp
    flow/match/highlight.cpp
    flow/match/market.cpp
    flow/match/match.cpp
    flow/match/match_access.cpp
    flow/match/match_flow.cpp
    flow/match/standings.cpp
    flow/match/phases/awards.cpp
    flow/match/phases/brief.cpp
    flow/match/phases/build.cpp
    flow/match/phases/countdown.cpp
    flow/match/phases/final.cpp
    flow/match/phases/highlight.cpp
    flow/match/phases/lobby.cpp
    flow/match/phases/market.cpp
    flow/match/phases/outro.cpp
    flow/match/phases/play.cpp
    flow/match/phases/results.cpp)
target_include_directories(nuts_bolts_flow PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/flow)
target_link_libraries(nuts_bolts_flow PUBLIC nuts_bolts_simulation)
nuts_bolts_set_warnings(nuts_bolts_flow)

# Offline trials for nb_sim and balance_report; no window, no SDL.
add_library(nuts_bolts_batch STATIC
    batch/balance.cpp
    batch/random_blueprint.cpp
    batch/trial.cpp)
target_include_directories(nuts_bolts_batch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nuts_bolts_batch PUBLIC nuts_bolts_flow)
nuts_bolts_set_warnings(nuts_bolts_batch)

# Sounds, hit feel and the computers' talk, made from the match without drawing or playing them.
add_library(nuts_bolts_fx STATIC
    fx/banter.cpp
    fx/fx.cpp
    fx/synth.cpp)
target_include_directories(nuts_bolts_fx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nuts_bolts_fx PUBLIC nuts_bolts_flow)
nuts_bolts_set_warnings(nuts_bolts_fx)

# Drawing.
add_library(nuts_bolts_view STATIC
    view/arena_view.cpp
    view/banter_layer.cpp
    view/bench_overlay.cpp
    view/body_visual.cpp
    view/brief_view.cpp
    view/click_zones.cpp
    view/craft.cpp
    view/draw2d.cpp
    view/font.cpp
    view/highlight_view.cpp
    view/impact_layer.cpp
    view/labels.cpp
    view/match_view.cpp
    view/replay_screen.cpp
    view/rig_preview.cpp
    view/touch_overlay.cpp
    view/transition.cpp)
target_link_libraries(nuts_bolts_view PUBLIC nuts_bolts_fx SDL3::SDL3-static PRIVATE nuts_bolts_stb)
nuts_bolts_set_warnings(nuts_bolts_view)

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

# The program around the game: window loop, command line modes, data files. Everything but main()
# lives in a library so the tests can link it too.
add_library(nuts_bolts_app STATIC
    app/audio_out.cpp
    app/cli_modes.cpp
    app/frame_capture.cpp
    app/game_assets.cpp
    app/game_screen.cpp
    app/screen_input.cpp
    app/window_loop.cpp)
target_link_libraries(nuts_bolts_app PUBLIC nuts_bolts_view nuts_bolts_platform)
nuts_bolts_set_warnings(nuts_bolts_app)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    # Development builds read the source tree's assets/ directly, so saving a file there
    # reloads it in the running game.
    target_compile_definitions(nuts_bolts_app PRIVATE NUTS_BOLTS_SOURCE_ASSET_DIR="${NUTS_BOLTS_ASSET_DIR}")
endif()

add_executable(nuts_bolts
    main.cpp
    ${NUTS_BOLTS_ASSET_FILES}
    ${NUTS_BOLTS_FONT_FILES})
target_link_libraries(nuts_bolts PRIVATE nuts_bolts_app)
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
    # Packaged builds read this copy; development builds prefer the source tree (nuts_bolts_app).
    add_custom_command(TARGET nuts_bolts POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${NUTS_BOLTS_ASSET_DIR} $<TARGET_FILE_DIR:nuts_bolts>/assets
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${NUTS_BOLTS_FONT_DIR} $<TARGET_FILE_DIR:nuts_bolts>/fonts
        VERBATIM)
endif()
