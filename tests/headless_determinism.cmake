# Runs prosthetic_olympics headless twice and checks the output is well formed and identical.
# Usage: cmake -DEXE=<path to prosthetic_olympics> -P headless_determinism.cmake
if(NOT EXE)
    message(FATAL_ERROR "EXE is not set")
endif()

set(_outputs "")
foreach(_run RANGE 1 2)
    execute_process(
        COMMAND ${EXE} --headless-ticks 600
        RESULT_VARIABLE _code
        OUTPUT_VARIABLE _out
        ERROR_VARIABLE _err)
    if(NOT _code EQUAL 0)
        message(FATAL_ERROR "run ${_run}: exit code ${_code} (stderr: ${_err})")
    endif()
    if(NOT _out MATCHES "^ticks=600 hash=[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]\n?$")
        message(FATAL_ERROR "run ${_run}: unexpected output: [${_out}]")
    endif()
    list(APPEND _outputs "${_out}")
endforeach()

list(GET _outputs 0 _first)
list(GET _outputs 1 _second)
if(NOT _first STREQUAL _second)
    message(FATAL_ERROR "outputs differ: [${_first}] vs [${_second}]")
endif()
message(STATUS "headless determinism OK: ${_first}")
