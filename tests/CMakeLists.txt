if(NOT PROSTHETIC_ENABLE_ASSERTS)
    message(FATAL_ERROR "prosthetic_tests requires PROSTHETIC_ENABLE_ASSERTS=ON")
endif()

include(Catch)

add_executable(prosthetic_tests
    asset/test_asset_systems.cpp
    ecs/test_archetype.cpp
    ecs/test_command_buffer.cpp
    ecs/test_chunk_allocator.cpp
    ecs/test_component.cpp
    ecs/test_query.cpp
    ecs/test_scheduler.cpp
    ecs/test_world.cpp
    game/test_blueprint.cpp
    game/test_blueprint_code.cpp
    game/test_theme.cpp
    game/test_bench.cpp
    game/test_events.cpp
    game/test_rollback_spike.cpp
    game/test_bots.cpp
    game/test_match.cpp
    game/test_replay.cpp
    game/test_sim.cpp
    game/test_text.cpp
    game/test_ghosts.cpp
    game/test_rig_physics.cpp
    game/test_tuning.cpp
    game/test_camera.cpp
    game/test_impacts.cpp
    game/test_fx.cpp
    game/test_banter.cpp
    game/test_highlight.cpp
    input/test_input.cpp
    input/test_touch_systems.cpp
    physics/test_physics.cpp
    unit/test_allocators.cpp
    unit/test_assert.cpp
    unit/test_fixed_step_clock.cpp
    unit/test_fixed_vector.cpp
    unit/test_math.cpp
    unit/test_ring_buffer.cpp
    unit/test_rng_hash.cpp
    unit/test_slot_map.cpp
    support/alloc_counter.cpp)
target_link_libraries(prosthetic_tests PRIVATE prosthetic_game Catch2::Catch2WithMain)
target_compile_definitions(prosthetic_tests PRIVATE PROSTHETIC_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
target_include_directories(prosthetic_tests PRIVATE support)
prosthetic_set_warnings(prosthetic_tests)

catch_discover_tests(prosthetic_tests)

add_test(NAME headless_determinism
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:prosthetic_olympics> -P ${CMAKE_CURRENT_SOURCE_DIR}/headless_determinism.cmake)
add_test(NAME replay_determinism
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:prosthetic_olympics> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/replay_logs
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/replay_determinism.cmake)
if(TARGET po_sim)
    add_test(NAME sim_threads
             COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:po_sim> -DOUT=${CMAKE_CURRENT_BINARY_DIR}/sim_threads
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/sim_threads.cmake)
endif()
