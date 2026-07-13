#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "encode_rs_char_impl.hpp"

namespace {

using Init = void *(*)(int, int, int, int, int, int);
using Encode = void (*)(void *, unsigned char *, unsigned char *);
using Free = void (*)(void *);

struct Api {
    void *library;
    Init init;
    Encode encode;
    Free free;
};

struct Encoder {
    const Api *api;
    Encode encode;
};

struct Workload {
    int roots;
    int data_symbols;
    size_t codewords;
    std::vector<unsigned char> data;
    std::vector<unsigned char> parity;
};

struct Sample {
    double seconds;
    double mib_per_second;
    double nanoseconds_per_codeword;
};

struct Speeds {
    Sample reference;
    Sample runtime;
    Sample fixed;
};

template <int Roots>
void encode_fixed(void *p, unsigned char *data, unsigned char *parity)
{
    const auto& state = *static_cast<struct rs *>(p);
    libfec_cpp::encode_rs_char_fixed<Roots>(state, data, parity);
}

volatile uint64_t checksum_sink;

template <typename Function>
Function load_symbol(void *library, const char *name)
{
    void *symbol = dlsym(library, name);
    if (symbol == nullptr) {
        std::fprintf(stderr, "missing symbol %s: %s\n", name, dlerror());
        std::exit(1);
    }
    Function function;
    static_assert(sizeof(function) == sizeof(symbol));
    std::memcpy(&function, &symbol, sizeof(function));
    return function;
}

Api load_api(const char *path)
{
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (library == nullptr) {
        std::fprintf(stderr, "failed to load %s: %s\n", path, dlerror());
        std::exit(1);
    }
    return {
        library,
        load_symbol<Init>(library, "init_rs_char"),
        load_symbol<Encode>(library, "encode_rs_char"),
        load_symbol<Free>(library, "free_rs_char"),
    };
}

Workload make_workload(int roots)
{
    constexpr size_t kCodewords = 256;
    const int data_symbols = 255 - roots;
    Workload workload = {
        roots,
        data_symbols,
        kCodewords,
        std::vector<unsigned char>(kCodewords * data_symbols),
        std::vector<unsigned char>(kCodewords * roots),
    };
    uint32_t state = 0x12345678u;
    for (unsigned char& value : workload.data) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        value = static_cast<unsigned char>(state);
    }
    return workload;
}

void verify_outputs(const Encoder& reference, const Encoder& runtime,
        const Encoder& fixed, Workload& workload)
{
    void *reference_rs = reference.api->init(
        8, 0x11d, 0, 1, workload.roots, 0);
    void *runtime_rs = runtime.api->init(
        8, 0x11d, 0, 1, workload.roots, 0);
    void *fixed_rs = fixed.api->init(
        8, 0x11d, 0, 1, workload.roots, 0);
    if (reference_rs == nullptr || runtime_rs == nullptr ||
            fixed_rs == nullptr) {
        std::fprintf(stderr, "init failed for roots=%d\n", workload.roots);
        std::exit(1);
    }

    std::vector<unsigned char> reference_parity(workload.parity.size());
    std::vector<unsigned char> runtime_parity(workload.parity.size());
    std::vector<unsigned char> fixed_parity(workload.parity.size());
    for (size_t codeword = 0; codeword < workload.codewords; ++codeword) {
        unsigned char *data = workload.data.data() +
            codeword * static_cast<size_t>(workload.data_symbols);
        reference.encode(reference_rs, data, reference_parity.data() +
            codeword * static_cast<size_t>(workload.roots));
        runtime.encode(runtime_rs, data, runtime_parity.data() +
            codeword * static_cast<size_t>(workload.roots));
        fixed.encode(fixed_rs, data, fixed_parity.data() +
            codeword * static_cast<size_t>(workload.roots));
    }
    reference.api->free(reference_rs);
    runtime.api->free(runtime_rs);
    fixed.api->free(fixed_rs);

    if (reference_parity != runtime_parity ||
            reference_parity != fixed_parity) {
        std::fprintf(stderr, "parity differs for roots=%d\n", workload.roots);
        std::exit(1);
    }
}

Sample measure(const Encoder& encoder, Workload& workload, size_t calls)
{
    void *rs = encoder.api->init(8, 0x11d, 0, 1, workload.roots, 0);
    if (rs == nullptr) {
        std::fprintf(stderr, "init failed for roots=%d\n", workload.roots);
        std::exit(1);
    }

    unsigned char *data = workload.data.data();
    unsigned char *parity = workload.parity.data();
    unsigned char *const data_end = data + workload.data.size();
    for (size_t warmup = 0; warmup < workload.codewords; ++warmup) {
        encoder.encode(rs, data, parity);
        data += workload.data_symbols;
        parity += workload.roots;
    }

    data = workload.data.data();
    parity = workload.parity.data();
    const auto start = std::chrono::steady_clock::now();
    for (size_t call = 0; call < calls; ++call) {
        encoder.encode(rs, data, parity);
        data += workload.data_symbols;
        parity += workload.roots;
        if (data == data_end) {
            data = workload.data.data();
            parity = workload.parity.data();
        }
    }
    const auto end = std::chrono::steady_clock::now();
    encoder.api->free(rs);

    uint64_t checksum = 0;
    for (unsigned char value : workload.parity) {
        checksum = checksum * 131u + value;
    }
    checksum_sink = checksum;

    const double seconds = std::chrono::duration<double>(end - start).count();
    const double mib = static_cast<double>(calls) * workload.data_symbols /
        (1024.0 * 1024.0);
    return {
        seconds,
        mib / seconds,
        seconds * 1.0e9 / static_cast<double>(calls),
    };
}

size_t calibrate(const Encoder& encoder, Workload& workload)
{
    constexpr double kPilotSeconds = 0.05;
    constexpr double kTargetSeconds = 0.25;
    size_t calls = workload.codewords;
    Sample sample = measure(encoder, workload, calls);
    while (sample.seconds < kPilotSeconds) {
        calls *= 2;
        sample = measure(encoder, workload, calls);
    }
    calls = static_cast<size_t>(std::ceil(
        calls * kTargetSeconds / sample.seconds));
    const size_t remainder = calls % workload.codewords;
    return remainder == 0 ? calls : calls + workload.codewords - remainder;
}

Sample median(std::array<Sample, 6>& samples)
{
    std::sort(samples.begin(), samples.end(),
        [](const Sample& left, const Sample& right) {
            return left.mib_per_second < right.mib_per_second;
        });
    const Sample& lower = samples[samples.size() / 2 - 1];
    const Sample& upper = samples[samples.size() / 2];
    return {
        (lower.seconds + upper.seconds) / 2,
        (lower.mib_per_second + upper.mib_per_second) / 2,
        (lower.nanoseconds_per_codeword +
            upper.nanoseconds_per_codeword) / 2,
    };
}

Speeds interleaved_medians(const Encoder& reference, const Encoder& runtime,
        const Encoder& fixed, Workload& workload)
{
    const std::array<const Encoder *, 3> encoders = {
        &reference, &runtime, &fixed,
    };
    const std::array<std::array<size_t, 3>, 6> orders = {{
        {{0, 1, 2}}, {{1, 2, 0}}, {{2, 0, 1}},
        {{2, 1, 0}}, {{1, 0, 2}}, {{0, 2, 1}},
    }};
    const std::array<size_t, 3> calls = {
        calibrate(reference, workload),
        calibrate(runtime, workload),
        calibrate(fixed, workload),
    };
    std::array<std::array<Sample, 6>, 3> samples;
    std::array<size_t, 3> sample_index = {};
    for (const auto& order : orders) {
        for (size_t path : order) {
            samples[path][sample_index[path]++] =
                measure(*encoders[path], workload, calls[path]);
        }
    }
    return {
        median(samples[0]),
        median(samples[1]),
        median(samples[2]),
    };
}

}  // namespace

template <int Roots>
void benchmark_root(const Api& reference, const Api& candidate)
{
    const Encoder reference_encoder = {&reference, reference.encode};
    const Encoder runtime_encoder = {&candidate, candidate.encode};
    const Encoder fixed_encoder = {
        &candidate, encode_fixed<Roots>,
    };
    Workload workload = make_workload(Roots);
    verify_outputs(reference_encoder, runtime_encoder, fixed_encoder,
        workload);
    const Speeds speeds = interleaved_medians(reference_encoder,
        runtime_encoder, fixed_encoder, workload);
    std::printf("%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",
        Roots, speeds.reference.mib_per_second,
        speeds.runtime.mib_per_second, speeds.fixed.mib_per_second,
        speeds.runtime.mib_per_second / speeds.reference.mib_per_second,
        speeds.fixed.mib_per_second / speeds.reference.mib_per_second,
        speeds.fixed.mib_per_second / speeds.runtime.mib_per_second,
        speeds.reference.nanoseconds_per_codeword,
        speeds.runtime.nanoseconds_per_codeword,
        speeds.fixed.nanoseconds_per_codeword);
}

int main()
{
    const Api reference = load_api(REFERENCE_LIBFEC);
    const Api candidate = load_api(NEW_LIBFEC);

    std::puts("roots,reference_mib_s,runtime_mib_s,template_mib_s,"
        "runtime_speedup,template_speedup,template_vs_runtime,"
        "reference_ns,runtime_ns,template_ns");
    benchmark_root<1>(reference, candidate);
    benchmark_root<2>(reference, candidate);
    benchmark_root<4>(reference, candidate);
    benchmark_root<8>(reference, candidate);
    benchmark_root<16>(reference, candidate);
    benchmark_root<32>(reference, candidate);
    benchmark_root<64>(reference, candidate);
    benchmark_root<128>(reference, candidate);
    benchmark_root<254>(reference, candidate);

    dlclose(candidate.library);
    dlclose(reference.library);
    return 0;
}
