add_executable(po_game main.cpp)
target_link_libraries(po_game PRIVATE po_engine)
po_set_warnings(po_game)
