# The layers (docs/architecture.md): engine <- data <- simulation <- flow <- fx <- view <- app.
# Only the platform library, the view and the program know SDL; nothing below them can include it.
add_library(nuts_bolts_engine STATIC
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
    physics/physics_systems.cpp)
target_include_directories(nuts_bolts_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(nuts_bolts_engine PUBLIC cxx_std_20)
target_link_libraries(nuts_bolts_engine PUBLIC nlohmann_json::nlohmann_json box2d::box2d)
nuts_bolts_set_warnings(nuts_bolts_engine)

# PUBLIC so every consumer sees the identical assert setting (avoids ODR violations).
if(NUTS_BOLTS_ENABLE_ASSERTS)
    target_compile_definitions(nuts_bolts_engine PUBLIC NUTS_BOLTS_ENABLE_ASSERTS)
endif()

# The window, the devices and SDL itself.
add_library(nuts_bolts_platform STATIC
    platform/input_devices.cpp
    platform/sdl_context.cpp
    platform/window.cpp)
target_link_libraries(nuts_bolts_platform PUBLIC nuts_bolts_engine SDL3::SDL3-static)
nuts_bolts_set_warnings(nuts_bolts_platform)
