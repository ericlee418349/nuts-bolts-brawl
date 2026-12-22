# Lists the headers under the given folders in a target, so IDE projects show them (they are not
# compiled on their own). Folders are relative to the calling CMakeLists.txt.
function(nuts_bolts_list_headers target)
    foreach(folder IN LISTS ARGN)
        file(GLOB_RECURSE headers CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${folder}/*.hpp)
        target_sources(${target} PRIVATE ${headers})
    endforeach()
    get_target_property(sources ${target} SOURCES)
    list(FILTER sources INCLUDE REGEX "\\.(hpp|cpp)$")
    source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${sources})
endfunction()
