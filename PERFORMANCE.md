# Encoder performance

The benchmark compares the system `libfec.so.0` with the library built from
this repository. Both implementations are loaded into the same process with
`dlopen()`, receive identical high-entropy codewords, and use the public
runtime-roots API. Five measurements are interleaved in alternating order and
the median throughput is reported.

Reference platform:

- AMD EPYC 7543P, 2 virtual CPUs, x86-64;
- Clang 20, CMake `Release` (`-O3 -DNDEBUG`), no CPU-specific flags;
- 16 MiB of logical input per measurement;
- system reference `/lib/x86_64-linux-gnu/libfec.so.0`.

| roots | system MiB/s | libfec-cpp MiB/s | speedup |
|------:|-------------:|-----------------:|--------:|
| 1 | 116.2 | 194.8 | 1.68x |
| 2 | 85.0 | 183.0 | 2.15x |
| 4 | 64.8 | 178.4 | 2.75x |
| 8 | 37.3 | 147.0 | 3.94x |
| 16 | 23.9 | 117.5 | 4.92x |
| 32 | 14.3 | 99.3 | 6.96x |
| 64 | 7.8 | 86.6 | 11.09x |
| 128 | 4.1 | 73.9 | 18.23x |
| 254 | 2.4 | 28.5 | 11.94x |

The exact values depend on the CPU and compiler. The benchmark is intended to
show the scaling trend and to catch regressions, rather than promise a fixed
throughput on other systems.

Run it with:

```sh
./build/benchmarks/encode_benchmark
```
