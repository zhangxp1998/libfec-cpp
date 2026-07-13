add_executable(encode_benchmark encode_benchmark.cpp)
add_dependencies(encode_benchmark fec_shared)
target_link_libraries(encode_benchmark PRIVATE dl)
target_include_directories(encode_benchmark PRIVATE ..)
target_compile_definitions(encode_benchmark PRIVATE
    NEW_LIBFEC="$<TARGET_FILE:fec_shared>"
    REFERENCE_LIBFEC="${REFERENCE_FEC_LIBRARY}"
)
target_compile_options(encode_benchmark PRIVATE -Wall -Wextra -Wpedantic)
