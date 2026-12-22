# The layers (docs/architecture.md): engine <- data <- simulation <- flow <- fx <- view <- app.
# Only the platform library, the view and the program know SDL; nothing below them can include it.
add_library(nuts_bolts_engine STATIC
    Asset/AssetSystems.cpp
    Asset/JsonFields.cpp
    Core/Assert.cpp
    Core/FixedStepClock.cpp
    Core/FrameArena.cpp
    Ecs/Archetype.cpp
    Ecs/ChunkAllocator.cpp
    Ecs/CommandBuffer.cpp
    Ecs/Component.cpp
    Ecs/EventWorld.cpp
    Ecs/Scheduler.cpp
    Ecs/World.cpp
    Input/PlayerInput.cpp
    Input/TouchSystems.cpp
    Physics/PhysicsSystems.cpp)
target_include_directories(nuts_bolts_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(nuts_bolts_engine PUBLIC cxx_std_20)
target_link_libraries(nuts_bolts_engine PUBLIC nlohmann_json::nlohmann_json box2d::box2d)
nuts_bolts_set_warnings(nuts_bolts_engine)
nuts_bolts_list_headers(nuts_bolts_engine Asset Core Ecs Input Physics)

# PUBLIC so every consumer sees the identical assert setting (avoids ODR violations).
if(NUTS_BOLTS_ENABLE_ASSERTS)
    target_compile_definitions(nuts_bolts_engine PUBLIC NUTS_BOLTS_ENABLE_ASSERTS)
endif()

# The window, the devices and SDL itself.
add_library(nuts_bolts_platform STATIC
    Platform/InputDevices.cpp
    Platform/SdlContext.cpp
    Platform/Window.cpp)
target_link_libraries(nuts_bolts_platform PUBLIC nuts_bolts_engine SDL3::SDL3-static)
nuts_bolts_set_warnings(nuts_bolts_platform)
nuts_bolts_list_headers(nuts_bolts_platform Platform)
