cmake_minimum_required(VERSION 3.16)
project(libfec_cpp VERSION 0.1.0 LANGUAGES C CXX)

include(CTest)
include(GNUInstallDirs)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(gen_ccsds_table EXCLUDE_FROM_ALL
    gen_ccsds.c
    init_rs_char_local.c
)
add_executable(gen_ccsds_basis EXCLUDE_FROM_ALL gen_ccsds_tal.c)

set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(ccsds_table "${generated_dir}/ccsds_tab.c")
set(ccsds_basis "${generated_dir}/ccsds_tal.c")

add_custom_command(
    OUTPUT "${ccsds_table}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_dir}"
    COMMAND "${CMAKE_COMMAND}"
        -DGENERATOR=$<TARGET_FILE:gen_ccsds_table>
        -DOUTPUT=${ccsds_table}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/run_generator.cmake"
    DEPENDS gen_ccsds_table
    VERBATIM
)
add_custom_target(generate_ccsds_tables
    DEPENDS "${ccsds_table}" "${ccsds_basis}"
)
add_custom_command(
    OUTPUT "${ccsds_basis}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_dir}"
    COMMAND "${CMAKE_COMMAND}"
        -DGENERATOR=$<TARGET_FILE:gen_ccsds_basis>
        -DOUTPUT=${ccsds_basis}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/run_generator.cmake"
    DEPENDS gen_ccsds_basis
    VERBATIM
)

set(libfec_sources
    fec.c
    sim.c
    viterbi27.c
    viterbi27_port.c
    viterbi29.c
    viterbi29_port.c
    viterbi39.c
    viterbi39_port.c
    viterbi615.c
    viterbi615_port.c
    encode_rs_char.cpp
    encode_rs_int.c
    encode_rs_8.c
    decode_rs_char.c
    decode_rs_int.c
    decode_rs_8.c
    init_rs_char.c
    init_rs_int.c
    "${ccsds_table}"
    encode_rs_ccsds.c
    decode_rs_ccsds.c
    "${ccsds_basis}"
    dotprod.c
    dotprod_port.c
    peakval.c
    peakval_port.c
    sumsq.c
    sumsq_port.c
    cpu_mode_unknown.c
)

add_library(fec_shared SHARED ${libfec_sources})
add_library(fec_static STATIC ${libfec_sources})
add_library(FEC::shared ALIAS fec_shared)
add_library(FEC::static ALIAS fec_static)
add_dependencies(fec_shared generate_ccsds_tables)
add_dependencies(fec_static generate_ccsds_tables)

foreach(target fec_shared fec_static)
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_compile_options(${target} PRIVATE
        $<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-Wpedantic>
        $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-fno-exceptions;-fno-rtti>
    )
    target_link_libraries(${target} PRIVATE m)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME fec
        LINKER_LANGUAGE C
    )
endforeach()

set_target_properties(fec_shared PROPERTIES
    VERSION 0.0.0
    SOVERSION 0
)
if(UNIX AND NOT APPLE)
    target_link_options(fec_shared PRIVATE "LINKER:--as-needed")
endif()

install(TARGETS fec_shared fec_static
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
)
install(FILES fec.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

if(BUILD_TESTING)
    find_library(REFERENCE_FEC_LIBRARY NAMES fec REQUIRED)
    add_subdirectory(tests)
    add_subdirectory(benchmarks)
endif()
