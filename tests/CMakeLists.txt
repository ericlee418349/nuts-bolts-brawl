if(NOT PO_ENABLE_ASSERTS)
    message(FATAL_ERROR "po_tests requires PO_ENABLE_ASSERTS=ON")
endif()

include(Catch)

add_executable(po_tests
    ecs/test_archetype.cpp
    ecs/test_command_buffer.cpp
    ecs/test_chunk_allocator.cpp
    ecs/test_component.cpp
    ecs/test_query.cpp
    ecs/test_scheduler.cpp
    ecs/test_world.cpp
    input/test_input.cpp
    input/test_touch_controls.cpp
    unit/test_allocators.cpp
    unit/test_assert.cpp
    unit/test_fixed_step_clock.cpp
    unit/test_fixed_vector.cpp
    unit/test_math.cpp
    unit/test_ring_buffer.cpp
    unit/test_rng_hash.cpp
    unit/test_slot_map.cpp
    support/alloc_counter.cpp)
target_link_libraries(po_tests PRIVATE po_engine Catch2::Catch2WithMain)
target_include_directories(po_tests PRIVATE support)
po_set_warnings(po_tests)

catch_discover_tests(po_tests)

add_test(NAME headless_determinism
         COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:po_game> -P ${CMAKE_CURRENT_SOURCE_DIR}/headless_determinism.cmake)
