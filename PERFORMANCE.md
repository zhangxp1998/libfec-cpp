# Encoder performance

The benchmark compares three implementations of the same Reed-Solomon
recurrence:

1. the system `libfec.so.0` C encoder;
2. this repository's libfec RS-char ABI-compatible runtime-roots C++ encoder;
3. the same C++ core instantiated with `Roots` as a template parameter.

The runtime and template paths share the same feedback-major product table and
forward sliding window. The template changes only whether the root count is
known at compile time. The template is header-only and has no pre-instantiated
root list or runtime dispatch table; benchmark call sites instantiate only the
root counts they measure. It is not exported by `libfec.so`, so the shared
library's four-function RS-char C ABI remains unchanged.

## Methodology

- AMD EPYC 7543P, 2 virtual CPUs, x86-64;
- benchmark process pinned to CPU 0;
- GCC 15 and Clang 20, CMake `Release` (`-O3 -DNDEBUG`);
- no CPU-specific flags, LTO, intrinsics, or handwritten assembly;
- 256 identical high-entropy codewords per workload;
- all three encoders invoked through the same function-pointer type;
- parity compared byte-for-byte before timing;
- each path independently calibrated to approximately 250 ms per sample;
- six samples run in all order permutations, with median throughput reported;
- initialization, warmup, and checksum are outside the timed region.

These are steady-state encode results. The runtime and template paths use the
same `init_rs_char()` product-table setup, whose one-time cost is amortized over
the codewords in a normal image or stream.

## Clang 20

| roots | system MiB/s | runtime MiB/s | template MiB/s | runtime/system | template/system | template/runtime |
|------:|-------------:|--------------:|---------------:|---------------:|----------------:|-----------------:|
| 1 | 123.7 | 197.5 | 521.7 | 1.60x | 4.22x | 2.64x |
| 2 | 89.1 | 180.7 | 283.4 | 2.03x | 3.18x | 1.57x |
| 4 | 61.6 | 170.3 | 227.3 | 2.77x | 3.69x | 1.34x |
| 8 | 35.3 | 138.2 | 147.1 | 3.91x | 4.16x | 1.06x |
| 16 | 21.7 | 119.1 | 137.2 | 5.48x | 6.31x | 1.15x |
| 32 | 14.2 | 92.8 | 80.4 | 6.55x | 5.67x | 0.87x |
| 64 | 7.9 | 88.9 | 110.2 | 11.22x | 13.92x | 1.24x |
| 128 | 4.1 | 71.0 | 89.3 | 17.47x | 21.95x | 1.26x |
| 254 | 2.1 | 25.5 | 28.2 | 12.33x | 13.67x | 1.11x |

## Compiler sensitivity

The template path is not uniformly faster. A fixed trip count can encourage
useful simplification, but it can also trigger an undesirable unrolling choice.
For example, Clang fully scalar-unrolls the 31 XOR operations for `Roots=32`,
making that instance slower than its vectorized runtime loop.

| roots | Clang template/runtime | GCC template/runtime |
|------:|-----------------------:|---------------------:|
| 1 | 2.64x | 2.70x |
| 2 | 1.57x | 2.02x |
| 4 | 1.34x | 1.74x |
| 8 | 1.06x | 1.32x |
| 16 | 1.15x | 0.77x |
| 32 | 0.87x | 1.09x |
| 64 | 1.24x | 1.08x |
| 128 | 1.26x | 1.14x |
| 254 | 1.11x | 0.80x |

This variability is why the ABI encoder remains runtime-roots rather than
silently dispatching to a hard-coded set of template instances.

Run the benchmark with:

```sh
taskset -c 0 ./build/benchmarks/encode_benchmark
```

The CSV output also includes nanoseconds per codeword, which is more intuitive
than MiB/s when `Roots=254` leaves only one data symbol per codeword.
