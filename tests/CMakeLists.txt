include(Catch)

add_executable(po_tests
    ecs/test_component.cpp
    unit/test_allocators.cpp
    unit/test_assert.cpp
    unit/test_fixed_vector.cpp
    unit/test_ring_buffer.cpp
    unit/test_rng_hash.cpp
    unit/test_slot_map.cpp
    support/alloc_counter.cpp)
target_link_libraries(po_tests PRIVATE po_engine Catch2::Catch2WithMain)
target_include_directories(po_tests PRIVATE support)
target_compile_definitions(po_tests PRIVATE PO_ENABLE_ASSERTS)
po_set_warnings(po_tests)

catch_discover_tests(po_tests)
