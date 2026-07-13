add_executable(abi_consumer abi_consumer.c)
add_dependencies(abi_consumer fec_shared)
target_link_libraries(abi_consumer PRIVATE "${REFERENCE_FEC_LIBRARY}")
add_test(NAME abi_drop_in COMMAND abi_consumer)
set_tests_properties(abi_drop_in PROPERTIES
    ENVIRONMENT "LD_LIBRARY_PATH=$<TARGET_FILE_DIR:fec_shared>"
)

add_executable(c_header_consumer abi_consumer.c)
target_link_libraries(c_header_consumer PRIVATE FEC::shared)
add_test(NAME c_header_consumer COMMAND c_header_consumer)

add_executable(differential_test differential_test.cpp)
add_dependencies(differential_test fec_shared)
target_link_libraries(differential_test PRIVATE dl)
target_include_directories(differential_test PRIVATE ..)
target_compile_definitions(differential_test PRIVATE
    NEW_LIBFEC="$<TARGET_FILE:fec_shared>"
    REFERENCE_LIBFEC="${REFERENCE_FEC_LIBRARY}"
)
target_compile_options(differential_test PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME rs_char_differential COMMAND differential_test)

add_test(NAME elf_abi_surface
    COMMAND "${CMAKE_COMMAND}"
        -DNEW_LIBRARY=$<TARGET_FILE:fec_shared>
        -DNM=${CMAKE_NM}
        -DREADELF=${CMAKE_READELF}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/check_abi.cmake"
)
