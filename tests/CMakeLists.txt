if(NOT NUTS_BOLTS_ENABLE_ASSERTS)
    message(FATAL_ERROR "nuts_bolts_tests requires NUTS_BOLTS_ENABLE_ASSERTS=ON")
endif()

include(Catch)

add_executable(nuts_bolts_tests
    Architecture/ModuleDependencyTests.cpp
    Asset/AssetSystemsTests.cpp
    Ecs/ArchetypeTests.cpp
    Ecs/CommandBufferTests.cpp
    Ecs/ChunkAllocatorTests.cpp
    Ecs/ComponentTests.cpp
    Ecs/EventWorldTests.cpp
    Ecs/QueryTests.cpp
    Ecs/SchedulerTests.cpp
    Ecs/WorldTests.cpp
    Game/BlueprintTests.cpp
    Game/BlueprintCodeTests.cpp
    Game/ThemeTests.cpp
    Game/BenchTests.cpp
    Game/ContestTests.cpp
    Game/RollbackSpikeTests.cpp
    Game/BotTests.cpp
    Game/MatchFlowTests.cpp
    Game/ReplayTests.cpp
    Game/BatchTests.cpp
    Game/SimulationStartupTests.cpp
    Game/TextTests.cpp
    Game/GameEventTests.cpp
    Game/GhostTests.cpp
    Game/RigPhysicsTests.cpp
    Game/TuningTests.cpp
    Game/CameraTests.cpp
    Game/ImpactTests.cpp
    Game/FxTests.cpp
    Game/BanterTests.cpp
    Game/HighlightTests.cpp
    Input/InputTests.cpp
    Input/TouchSystemsTests.cpp
    Physics/PhysicsTests.cpp
    Unit/AllocatorTests.cpp
    Unit/AssertTests.cpp
    Unit/FixedStepClockTests.cpp
    Unit/FixedVectorTests.cpp
    Unit/MathTests.cpp
    Unit/RingBufferTests.cpp
    Unit/RngHashTests.cpp
    Unit/SlotMapTests.cpp
    Support/AllocCounter.cpp)
target_link_libraries(nuts_bolts_tests PRIVATE nuts_bolts_app nuts_bolts_batch Catch2::Catch2WithMain)
target_compile_definitions(nuts_bolts_tests PRIVATE
    NUTS_BOLTS_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets"
    NUTS_BOLTS_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(nuts_bolts_tests PRIVATE Support)
nuts_bolts_set_warnings(nuts_bolts_tests)
nuts_bolts_list_headers(nuts_bolts_tests Architecture Asset Ecs Game Input Physics Unit Support)

catch_discover_tests(nuts_bolts_tests)

add_test(NAME headless_determinism
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:nuts_bolts> -P ${CMAKE_CURRENT_SOURCE_DIR}/headless_determinism.cmake)
add_test(NAME replay_determinism
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:nuts_bolts> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/replay_logs
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/replay_determinism.cmake)
if(TARGET nb_sim)
    add_test(NAME sim_threads
             COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:nb_sim> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/sim_threads
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/sim_threads.cmake)
endif()
