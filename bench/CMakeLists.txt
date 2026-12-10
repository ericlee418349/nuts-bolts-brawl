add_executable(po_bench ecs_bench.cpp)
# Linking po_engine also inherits its PUBLIC PO_ENABLE_ASSERTS definition (ODR consistency).
target_link_libraries(po_bench PRIVATE po_engine)
target_include_directories(po_bench SYSTEM PRIVATE ${nanobench_SOURCE_DIR}/src/include)
po_set_warnings(po_bench)
