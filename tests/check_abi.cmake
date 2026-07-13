foreach(variable NEW_LIBRARY REFERENCE_LIBRARY NM READELF)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "${variable} is required")
    endif()
endforeach()

execute_process(
    COMMAND "${READELF}" -d "${NEW_LIBRARY}"
    OUTPUT_VARIABLE dynamic_section
    COMMAND_ERROR_IS_FATAL ANY
)
if(NOT dynamic_section MATCHES "SONAME.*libfec\\.so\\.0")
    message(FATAL_ERROR "new library does not use SONAME libfec.so.0")
endif()

function(read_exports library output_variable)
    execute_process(
        COMMAND "${NM}" -D --defined-only "${library}"
        OUTPUT_VARIABLE symbols
        COMMAND_ERROR_IS_FATAL ANY
    )
    string(REPLACE "\n" ";" lines "${symbols}")
    set(exports)
    foreach(line IN LISTS lines)
        if(line MATCHES " [TDBR] ([^ ]+)$")
            set(symbol "${CMAKE_MATCH_1}")
            if(NOT symbol MATCHES "^__odr_asan_gen_")
                list(APPEND exports "${symbol}")
            endif()
        endif()
    endforeach()
    list(SORT exports)
    set(${output_variable} "${exports}" PARENT_SCOPE)
endfunction()

read_exports("${REFERENCE_LIBRARY}" reference_exports)
read_exports("${NEW_LIBRARY}" new_exports)
if(NOT new_exports STREQUAL reference_exports)
    message(FATAL_ERROR
        "exported ABI differs\nreference: ${reference_exports}\nnew: ${new_exports}")
endif()

foreach(symbol IN LISTS new_exports)
    if(symbol MATCHES "^_Z")
        message(FATAL_ERROR "C++ symbol leaked into C ABI: ${symbol}")
    endif()
endforeach()
