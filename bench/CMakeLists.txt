add_executable(nuts_bolts_bench ecs_bench.cpp)
# Linking nuts_bolts_engine also inherits its PUBLIC NUTS_BOLTS_ENABLE_ASSERTS definition (ODR consistency).
target_link_libraries(nuts_bolts_bench PRIVATE nuts_bolts_engine)
target_include_directories(nuts_bolts_bench SYSTEM PRIVATE ${nanobench_SOURCE_DIR}/src/include)
nuts_bolts_set_warnings(nuts_bolts_bench)
