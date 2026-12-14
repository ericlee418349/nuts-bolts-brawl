# nb_sim must write the same results.jsonl whatever the thread count: trials own their World
# and lines are written in trial order.
# Usage: cmake -DEXE=<path to nb_sim> -DOUT=<scratch dir> -P sim_threads.cmake
if(NOT EXE OR NOT OUT)
    message(FATAL_ERROR "EXE and OUT must be set")
endif()

file(REMOVE_RECURSE "${OUT}")
foreach(_threads 1 6)
    execute_process(
        COMMAND ${EXE} --out ${OUT}/t${_threads} --seeds 1..2 --random-blueprints 16 --threads ${_threads}
        RESULT_VARIABLE _code
        OUTPUT_VARIABLE _out
        ERROR_VARIABLE _err)
    if(NOT _code EQUAL 0)
        message(FATAL_ERROR "nb_sim --threads ${_threads} failed (${_code}): ${_err}")
    endif()
    file(READ "${OUT}/t${_threads}/results.jsonl" _lines_${_threads})
endforeach()
if(_lines_1 STREQUAL "")
    message(FATAL_ERROR "nb_sim wrote no results")
endif()
if(NOT _lines_1 STREQUAL _lines_6)
    message(FATAL_ERROR "results differ between 1 and 6 threads")
endif()
string(REGEX MATCHALL "\n" _newlines "${_lines_1}")
list(LENGTH _newlines _count)
message(STATUS "nb_sim: ${_count} identical lines on 1 and 6 threads")
