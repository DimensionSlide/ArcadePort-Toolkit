if(NOT GEN OR NOT CC OR NOT INC OR NOT SRC OR NOT HARNESS)
    message(FATAL_ERROR "emit test is missing a path")
endif()
set(dir "/tmp/arcadeport-emit")
file(MAKE_DIRECTORY "${dir}")
execute_process(COMMAND "${GEN}" "${dir}/gen.c" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "z80_emit_c failed: ${rc}")
endif()
execute_process(
    COMMAND "${CC}" -std=c99 -O2 -Wall -Wextra -Werror -I "${INC}"
            "${dir}/gen.c" "${SRC}" "${HARNESS}" -o "${dir}/run"
    RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "compiling emitted C failed: ${rc}")
endif()
execute_process(COMMAND "${dir}/run" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "emitted program failed: ${rc}")
endif()
