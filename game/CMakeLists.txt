# One library per layer. Data/, Simulation/ and Flow/ are include roots, so a header is named by its
# module ("Rig/RigComponents.hpp") and only a target that links the layer can find it. The other
# layers are named by their folder ("View/Craft.hpp"). tests/Architecture checks the directions.

# Numbers and designs: tuning, part catalogue, blueprints, theme.
add_library(nuts_bolts_data STATIC
    Data/Blueprint/Archetypes.cpp
    Data/Blueprint/Blueprint.cpp
    Data/Blueprint/BlueprintCode.cpp
    Data/Blueprint/StarterBlueprint.cpp
    Data/Parts/PartCatalog.cpp
    Data/Theme.cpp
    Data/Tuning/Tuning.cpp)
target_include_directories(nuts_bolts_data PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Data)
target_link_libraries(nuts_bolts_data PUBLIC nuts_bolts_engine)
nuts_bolts_set_warnings(nuts_bolts_data)
nuts_bolts_list_headers(nuts_bolts_data Data)

# What one arena tick does; Arena/ puts the other modules together.
add_library(nuts_bolts_simulation STATIC
    Simulation/Arena/Arena.cpp
    Simulation/Arena/ContestArena.cpp
    Simulation/Arena/ReplayArena.cpp
    Simulation/Arena/SimulationStartup.cpp
    Simulation/Bot/BotBrain.cpp
    Simulation/Bot/BotClaws.cpp
    Simulation/Bot/BotDesign.cpp
    Simulation/Bot/BotGhost.cpp
    Simulation/Bot/BotGoals.cpp
    Simulation/Bot/BotMove.cpp
    Simulation/Bot/BotParts.cpp
    Simulation/Contest/ContestRules.cpp
    Simulation/Contest/ContestComponents.cpp
    Simulation/Contest/ContestEvents.cpp
    Simulation/Contest/ContestHash.cpp
    Simulation/Contest/Ghosts.cpp
    Simulation/Contest/LevelBuilder.cpp
    Simulation/Contest/Rules/BridgeRules.cpp
    Simulation/Contest/Rules/HeistRules.cpp
    Simulation/Contest/Rules/HillRules.cpp
    Simulation/Contest/Rules/LivesRules.cpp
    Simulation/Contest/Rules/RaceRules.cpp
    Simulation/Contest/Rules/RingRules.cpp
    Simulation/Contest/Rules/SumoRules.cpp
    Simulation/Contest/Systems/UpdateContestClockSystem.cpp
    Simulation/Contest/Systems/UpdateContestantLifeSystem.cpp
    Simulation/Contest/Systems/EvaluateContestRulesSystem.cpp
    Simulation/Contest/Systems/MoveHazardSystem.cpp
    Simulation/Contest/Systems/ApplyWindSystem.cpp
    Simulation/Level/LevelComponents.cpp
    Simulation/Replay/InputLog.cpp
    Simulation/Replay/StateHash.cpp
    Simulation/Rig/RigAssembly.cpp
    Simulation/Rig/RigComponents.cpp
    Simulation/Rig/RigEvents.cpp
    Simulation/Rig/RigHash.cpp
    Simulation/Rig/RigSpawn.cpp
    Simulation/Rig/RigUtil.cpp
    Simulation/Rig/Systems/BeginTickSystem.cpp
    Simulation/Rig/Systems/BreakPartSystem.cpp
    Simulation/Rig/Systems/EnforceBodyLimitsSystem.cpp
    Simulation/Rig/Systems/UpdateGripSystem.cpp
    Simulation/Rig/Systems/AccumulateHitSystem.cpp
    Simulation/Rig/Systems/ApplyHornBlastSystem.cpp
    Simulation/Rig/Systems/ApplyMagnetPullSystem.cpp
    Simulation/Rig/Systems/DrivePartSystem.cpp
    Simulation/Rig/Systems/AttachDebrisSystem.cpp
    Simulation/Rig/Systems/UpdateRigGroundedSystem.cpp
    Simulation/Rig/Systems/MoveRigSystem.cpp
    Simulation/Rig/Systems/UpdateSuctionSystem.cpp
    Simulation/Rig/Systems/UpdateTapeSystem.cpp
    Simulation/Sandbox/SandboxLevel.cpp)
target_include_directories(nuts_bolts_simulation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Simulation)
target_link_libraries(nuts_bolts_simulation PUBLIC nuts_bolts_data)
nuts_bolts_set_warnings(nuts_bolts_simulation)
nuts_bolts_list_headers(nuts_bolts_simulation Simulation)

# The match around the arenas: build bench, phases, market, awards.
add_library(nuts_bolts_flow STATIC
    Flow/Bench/BuildBench.cpp
    Flow/Match/Autopilot.cpp
    Flow/Match/Awards.cpp
    Flow/Match/BotSeats.cpp
    Flow/Match/BriefOptions.cpp
    Flow/Match/DesignNote.cpp
    Flow/Match/ArenaEventReaders.cpp
    Flow/Match/HeadlessMatch.cpp
    Flow/Match/HighlightReel.cpp
    Flow/Match/Market.cpp
    Flow/Match/MatchFlow.cpp
    Flow/Match/MatchAccess.cpp
    Flow/Match/UpdateMatchPhaseSystem.cpp
    Flow/Match/Standings.cpp
    Flow/Match/Phases/AwardsPhase.cpp
    Flow/Match/Phases/BriefPhase.cpp
    Flow/Match/Phases/BuildPhase.cpp
    Flow/Match/Phases/CountdownPhase.cpp
    Flow/Match/Phases/FinalPhase.cpp
    Flow/Match/Phases/HighlightPhase.cpp
    Flow/Match/Phases/LobbyPhase.cpp
    Flow/Match/Phases/MarketPhase.cpp
    Flow/Match/Phases/OutroPhase.cpp
    Flow/Match/Phases/PlayPhase.cpp
    Flow/Match/Phases/ResultsPhase.cpp)
target_include_directories(nuts_bolts_flow PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Flow)
target_link_libraries(nuts_bolts_flow PUBLIC nuts_bolts_simulation)
nuts_bolts_set_warnings(nuts_bolts_flow)
nuts_bolts_list_headers(nuts_bolts_flow Flow)

# Offline trials for nb_sim and balance_report; no window, no SDL.
add_library(nuts_bolts_batch STATIC
    Batch/Balance.cpp
    Batch/RandomBlueprint.cpp
    Batch/Trial.cpp)
target_include_directories(nuts_bolts_batch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nuts_bolts_batch PUBLIC nuts_bolts_flow)
nuts_bolts_set_warnings(nuts_bolts_batch)
nuts_bolts_list_headers(nuts_bolts_batch Batch)

# Sounds, hit feel and the computers' talk, made from the match without drawing or playing them.
add_library(nuts_bolts_fx STATIC
    Fx/Banter.cpp
    Fx/FxContext.cpp
    Fx/Synth.cpp)
target_include_directories(nuts_bolts_fx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nuts_bolts_fx PUBLIC nuts_bolts_flow)
nuts_bolts_set_warnings(nuts_bolts_fx)
nuts_bolts_list_headers(nuts_bolts_fx Fx)

# Drawing.
add_library(nuts_bolts_view STATIC
    View/ArenaView.cpp
    View/BanterLayer.cpp
    View/BenchOverlay.cpp
    View/BodyVisual.cpp
    View/BriefView.cpp
    View/ClickZones.cpp
    View/Craft.cpp
    View/Draw2d.cpp
    View/Font.cpp
    View/HighlightView.cpp
    View/ImpactLayer.cpp
    View/Labels.cpp
    View/MatchView.cpp
    View/ReplayScreen.cpp
    View/RigPreview.cpp
    View/TouchOverlay.cpp
    View/Transition.cpp)
target_link_libraries(nuts_bolts_view PUBLIC nuts_bolts_fx SDL3::SDL3-static PRIVATE nuts_bolts_stb)
nuts_bolts_set_warnings(nuts_bolts_view)
nuts_bolts_list_headers(nuts_bolts_view View)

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
    App/AudioOut.cpp
    App/CliModes.cpp
    App/FrameCapture.cpp
    App/GameAssets.cpp
    App/GameScreen.cpp
    App/ScreenInput.cpp
    App/WindowLoop.cpp)
target_link_libraries(nuts_bolts_app PUBLIC nuts_bolts_view nuts_bolts_platform)
nuts_bolts_set_warnings(nuts_bolts_app)
nuts_bolts_list_headers(nuts_bolts_app App)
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
