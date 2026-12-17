# Offline tools: the batch simulator and the balance report (spec 3.2-3.4).
add_executable(nb_sim nb_sim/main.cpp)
target_link_libraries(nb_sim PRIVATE nuts_bolts_batch)
nuts_bolts_set_warnings(nb_sim)
target_compile_definitions(nb_sim PRIVATE NUTS_BOLTS_DEFAULT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/balance_report/main.cpp)
    add_executable(balance_report balance_report/main.cpp)
    target_link_libraries(balance_report PRIVATE nuts_bolts_batch)
    nuts_bolts_set_warnings(balance_report)
    target_compile_definitions(balance_report PRIVATE NUTS_BOLTS_DEFAULT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
endif()
