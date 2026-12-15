if(NOT GEN OR NOT CC OR NOT INC OR NOT SRC OR NOT EMIT OR NOT DECODE OR NOT HARNESS)
    message(FATAL_ERROR "i186 emit test is missing a path")
endif()
if(NOT OUT)
    set(OUT "/tmp/arcadeport-i186-emit")
endif()
file(MAKE_DIRECTORY "${OUT}")
execute_process(COMMAND "${GEN}" "${OUT}/gen.c" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "i186_emit_c failed: ${rc}")
endif()
execute_process(
    COMMAND "${CC}" -std=c99 -O2 -Wall -Wextra -Werror -I "${INC}"
            "${OUT}/gen.c" "${SRC}" "${EMIT}" "${DECODE}" "${HARNESS}" -o "${OUT}/run"
    RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "compiling emitted 80186 C failed: ${rc}")
endif()
execute_process(COMMAND "${OUT}/run" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "emitted 80186 program failed: ${rc}")
endif()
