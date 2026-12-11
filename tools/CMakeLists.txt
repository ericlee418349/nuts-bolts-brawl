# Offline tools: the batch simulator and the balance report (spec 3.2-3.4).
add_executable(po_sim po_sim/main.cpp)
target_link_libraries(po_sim PRIVATE prosthetic_game)
prosthetic_set_warnings(po_sim)
target_compile_definitions(po_sim PRIVATE PROSTHETIC_DEFAULT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/balance_report/main.cpp)
    add_executable(balance_report balance_report/main.cpp)
    target_link_libraries(balance_report PRIVATE prosthetic_game)
    prosthetic_set_warnings(balance_report)
    target_compile_definitions(balance_report PRIVATE PROSTHETIC_DEFAULT_ASSET_DIR="${PROJECT_SOURCE_DIR}/assets")
endif()
