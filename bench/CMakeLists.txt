add_executable(prosthetic_bench ecs_bench.cpp)
# Linking prosthetic_engine also inherits its PUBLIC PROSTHETIC_ENABLE_ASSERTS definition (ODR consistency).
target_link_libraries(prosthetic_bench PRIVATE prosthetic_engine)
target_include_directories(prosthetic_bench SYSTEM PRIVATE ${nanobench_SOURCE_DIR}/src/include)
prosthetic_set_warnings(prosthetic_bench)
