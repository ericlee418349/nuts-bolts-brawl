add_library(po_engine STATIC
    core/assert.cpp
    core/fixed_step_clock.cpp
    core/frame_arena.cpp
    ecs/archetype.cpp
    ecs/chunk_allocator.cpp
    ecs/command_buffer.cpp
    ecs/component.cpp
    ecs/scheduler.cpp
    ecs/world.cpp)
target_include_directories(po_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(po_engine PUBLIC cxx_std_20)
po_set_warnings(po_engine)

# PUBLIC so every consumer sees the identical assert setting (avoids ODR violations).
if(PO_ENABLE_ASSERTS)
    target_compile_definitions(po_engine PUBLIC PO_ENABLE_ASSERTS)
endif()
