#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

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

template <typename Function>
Function load_symbol(void *library, const char *name)
{
    void *symbol = dlsym(library, name);
    if (symbol == nullptr) {
        std::fprintf(stderr, "missing symbol %s: %s\n", name, dlerror());
        std::exit(1);
    }
    Function function;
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

double run(const Api& api, int roots)
{
    const int data_symbols = 255 - roots;
    const size_t target_bytes = 16u * 1024u * 1024u;
    const size_t iterations = std::clamp<size_t>(
        target_bytes / static_cast<size_t>(data_symbols), 10000, 1000000);
    std::vector<unsigned char> data(data_symbols);
    std::vector<unsigned char> parity(roots);
    uint32_t state = 0x12345678u;
    for (unsigned char& value : data) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        value = static_cast<unsigned char>(state);
    }

    void *rs = api.init(8, 0x11d, 0, 1, roots, 0);
    if (rs == nullptr) {
        std::fprintf(stderr, "init failed for roots=%d\n", roots);
        std::exit(1);
    }
    for (int warmup = 0; warmup < 100; ++warmup) {
        api.encode(rs, data.data(), parity.data());
        data[0] ^= parity[0];
    }

    const auto start = std::chrono::steady_clock::now();
    for (size_t iteration = 0; iteration < iterations; ++iteration) {
        api.encode(rs, data.data(), parity.data());
        data[0] ^= parity[static_cast<size_t>(iteration) % parity.size()];
    }
    const auto end = std::chrono::steady_clock::now();
    api.free(rs);

    const double seconds = std::chrono::duration<double>(end - start).count();
    const double mib = static_cast<double>(iterations) * data_symbols /
        (1024.0 * 1024.0);
    return mib / seconds;
}

struct Speeds {
    double reference;
    double candidate;
};

Speeds interleaved_medians(const Api& reference, const Api& candidate, int roots)
{
    std::array<double, 5> reference_speeds;
    std::array<double, 5> candidate_speeds;
    for (size_t repeat = 0; repeat < reference_speeds.size(); ++repeat) {
        if ((repeat & 1u) == 0) {
            reference_speeds[repeat] = run(reference, roots);
            candidate_speeds[repeat] = run(candidate, roots);
        } else {
            candidate_speeds[repeat] = run(candidate, roots);
            reference_speeds[repeat] = run(reference, roots);
        }
    }
    std::sort(reference_speeds.begin(), reference_speeds.end());
    std::sort(candidate_speeds.begin(), candidate_speeds.end());
    return {
        reference_speeds[reference_speeds.size() / 2],
        candidate_speeds[candidate_speeds.size() / 2],
    };
}

}  // namespace

int main()
{
    const Api reference = load_api(REFERENCE_LIBFEC);
    const Api candidate = load_api(NEW_LIBFEC);
    const int roots[] = {1, 2, 4, 8, 16, 32, 64, 128, 254};

    std::puts("roots,reference_mib_s,candidate_mib_s,speedup");
    for (int root : roots) {
        const Speeds speeds = interleaved_medians(reference, candidate, root);
        std::printf("%d,%.3f,%.3f,%.3f\n", root, speeds.reference,
            speeds.candidate, speeds.candidate / speeds.reference);
    }

    dlclose(candidate.library);
    dlclose(reference.library);
    return 0;
}
