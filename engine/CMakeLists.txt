add_library(prosthetic_engine STATIC
    asset/asset_systems.cpp
    asset/json_fields.cpp
    core/assert.cpp
    core/fixed_step_clock.cpp
    core/frame_arena.cpp
    ecs/archetype.cpp
    ecs/chunk_allocator.cpp
    ecs/command_buffer.cpp
    ecs/component.cpp
    ecs/scheduler.cpp
    ecs/world.cpp
    input/player_input.cpp
    input/touch_systems.cpp
    physics/physics_systems.cpp
    platform/input_devices.cpp
    platform/render_systems.cpp
    platform/sdl_context.cpp
    platform/window.cpp
    view/view_systems.cpp)
target_include_directories(prosthetic_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(prosthetic_engine PUBLIC cxx_std_20)
target_link_libraries(prosthetic_engine PUBLIC SDL3::SDL3-static nlohmann_json::nlohmann_json box2d::box2d)
prosthetic_set_warnings(prosthetic_engine)

# PUBLIC so every consumer sees the identical assert setting (avoids ODR violations).
if(PROSTHETIC_ENABLE_ASSERTS)
    target_compile_definitions(prosthetic_engine PUBLIC PROSTHETIC_ENABLE_ASSERTS)
endif()
