if(NOT NUTS_BOLTS_ENABLE_ASSERTS)
    message(FATAL_ERROR "nuts_bolts_tests requires NUTS_BOLTS_ENABLE_ASSERTS=ON")
endif()

include(Catch)

add_executable(nuts_bolts_tests
    architecture/test_module_dependencies.cpp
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
    game/test_simulation_startup.cpp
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
target_link_libraries(nuts_bolts_tests PRIVATE nuts_bolts_app nuts_bolts_batch Catch2::Catch2WithMain)
target_compile_definitions(nuts_bolts_tests PRIVATE
    NUTS_BOLTS_TEST_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets"
    NUTS_BOLTS_TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_include_directories(nuts_bolts_tests PRIVATE support)
nuts_bolts_set_warnings(nuts_bolts_tests)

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
