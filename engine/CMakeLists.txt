add_library(po_engine STATIC
    core/assert.cpp
    core/frame_arena.cpp
    ecs/component.cpp)
target_include_directories(po_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(po_engine PUBLIC cxx_std_20)
po_set_warnings(po_engine)
