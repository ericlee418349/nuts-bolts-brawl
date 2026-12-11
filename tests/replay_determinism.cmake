# L2 determinism: records a bots-only match, then re-simulates every saved input log twice and
# checks each tick's hash against the recording.
# Usage: cmake -DEXE=<path to prosthetic_olympics> -DOUT=<scratch dir> -P replay_determinism.cmake
if(NOT EXE OR NOT OUT)
    message(FATAL_ERROR "EXE and OUT must be set")
endif()

file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
execute_process(
    COMMAND ${EXE} --headless-match 3 --save-records ${OUT}
    RESULT_VARIABLE _code
    OUTPUT_VARIABLE _out
    ERROR_VARIABLE _err)
if(NOT _code EQUAL 0)
    message(FATAL_ERROR "recording failed (${_code}): ${_err}")
endif()

file(GLOB _logs "${OUT}/*.porec")
list(LENGTH _logs _count)
if(_count EQUAL 0)
    message(FATAL_ERROR "no input logs were saved: [${_out}]")
endif()

foreach(_log IN LISTS _logs)
    set(_results "")
    foreach(_run RANGE 1 2)
        execute_process(
            COMMAND ${EXE} --verify-replay ${_log}
            RESULT_VARIABLE _code
            OUTPUT_VARIABLE _check
            ERROR_VARIABLE _err)
        if(NOT _code EQUAL 0 OR NOT _check MATCHES "^replay ok ticks=[0-9]+ hash=[0-9a-f]+")
            message(FATAL_ERROR "${_log} run ${_run}: [${_check}] ${_err}")
        endif()
        list(APPEND _results "${_check}")
    endforeach()
    list(GET _results 0 _a)
    list(GET _results 1 _b)
    if(NOT _a STREQUAL _b)
        message(FATAL_ERROR "${_log}: runs differ [${_a}] vs [${_b}]")
    endif()
    message(STATUS "${_log}: ${_a}")
endforeach()
