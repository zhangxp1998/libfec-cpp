cmake_minimum_required(VERSION 3.16)
project(libfec_cpp VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(libfec_sources rs_char.cpp)

add_library(fec_shared SHARED ${libfec_sources})
add_library(fec_static STATIC ${libfec_sources})
add_library(FEC::shared ALIAS fec_shared)
add_library(FEC::static ALIAS fec_static)
foreach(target fec_shared fec_static)
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_compile_options(${target} PRIVATE
        -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti
    )
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME fec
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
    enable_language(C)
    set(CMAKE_C_STANDARD 11)
    set(CMAKE_C_STANDARD_REQUIRED ON)
    set(CMAKE_C_EXTENSIONS OFF)
    find_library(REFERENCE_FEC_LIBRARY NAMES fec REQUIRED)
    add_subdirectory(tests)
    add_subdirectory(benchmarks)
endif()
