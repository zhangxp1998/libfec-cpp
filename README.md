# libfec-cpp

`libfec-cpp` is a focused C++17 implementation of Phil Karn libfec's
general-purpose Reed-Solomon byte codec. It exports the original C ABI for four
functions:

```c
void *init_rs_char(int symsize, int gfpoly, int fcr, int prim,
        int nroots, int pad);
void encode_rs_char(void *rs, unsigned char *data, unsigned char *parity);
int decode_rs_char(void *rs, unsigned char *data, int *eras_pos,
        int no_eras);
void free_rs_char(void *rs);
```

The shared library keeps SONAME `libfec.so.0`, so an existing C program that
uses only this RS-char API can load it without recompilation. This repository
does not implement the rest of libfec's historical Viterbi, integer-RS, CCSDS,
DSP, or simulation API and is therefore not a drop-in replacement for programs
that use those symbols. Codec handles are private to the library that created
them and must not be mixed between implementations.

The encoder remains fully runtime-configurable: `symsize`, `gfpoly`, `fcr`,
`prim`, `nroots`, and `pad` are supplied to `init_rs_char()`. Its main
optimizations are:

- a forward sliding parity window instead of one `memmove()` per data symbol;
- a feedback-major product table built once during initialization;
- a contiguous XOR loop that GCC and Clang can auto-vectorize.

The repository also contains a header-only fixed-roots variant for controlled
compiler experiments. It is private and is not installed.

## Build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```

Tests use an installed libfec as a differential oracle. To build the standalone
C++ library without it, configure with `-DBUILD_TESTING=OFF`.

The test suite verifies:

- C source and binary compatibility for the four exported functions;
- exact parity, erasure handling, and error correction against a reference
  libfec across fields, polynomials, root counts, padding, and data patterns;
- an exact four-symbol ELF export surface and SONAME `libfec.so.0`.

Run the standalone encoder benchmark with:

```sh
taskset -c 0 ./build/benchmarks/encode_benchmark
```

See [PERFORMANCE.md](PERFORMANCE.md) for methodology and results.

## License and origin

The Reed-Solomon implementation derives from Phil Karn's libfec and is
available under the GNU Lesser General Public License. See [lesser.txt](lesser.txt).
