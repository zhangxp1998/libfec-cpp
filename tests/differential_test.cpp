#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "encode_rs_char_impl.hpp"

namespace {

using Init = void *(*)(int, int, int, int, int, int);
using Encode = void (*)(void *, unsigned char *, unsigned char *);
using Decode = int (*)(void *, unsigned char *, int *, int);
using Free = void (*)(void *);

struct Api {
    void *library;
    Init init;
    Encode encode;
    Decode decode;
    Free free;
};

struct Params {
    int symsize;
    int gfpoly;
    int fcr;
    int prim;
    int roots;
    int pad;
};

template <int Roots>
void encode_fixed(void *p, unsigned char *data, unsigned char *parity)
{
    const auto& state = *static_cast<struct rs *>(p);
    libfec_cpp::encode_rs_char_fixed<Roots>(state, data, parity);
}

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
        load_symbol<Decode>(library, "decode_rs_char"),
        load_symbol<Free>(library, "free_rs_char"),
    };
}

[[noreturn]] void fail(const char *reason, const Params& p, int pattern)
{
    std::fprintf(stderr,
        "%s: mm=%d poly=0x%x fcr=%d prim=%d roots=%d pad=%d pattern=%d\n",
        reason, p.symsize, p.gfpoly, p.fcr, p.prim, p.roots, p.pad,
        pattern);
    std::exit(1);
}

void fill_data(std::vector<unsigned char>& data, int pattern, int mask)
{
    uint32_t state = 0x9e3779b9u ^ static_cast<uint32_t>(pattern);
    for (size_t i = 0; i < data.size(); ++i) {
        switch (pattern) {
        case 0:
            data[i] = 0;
            break;
        case 1:
            data[i] = static_cast<unsigned char>(mask);
            break;
        case 2:
            data[i] = static_cast<unsigned char>(i & mask);
            break;
        default:
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            data[i] = static_cast<unsigned char>(state & mask);
            break;
        }
    }
}

void check_params(const Api& reference, const Api& candidate,
        const Params& p, Encode template_encode = nullptr)
{
    void *old_rs = reference.init(p.symsize, p.gfpoly, p.fcr, p.prim,
        p.roots, p.pad);
    void *new_rs = candidate.init(p.symsize, p.gfpoly, p.fcr, p.prim,
        p.roots, p.pad);
    if ((old_rs == nullptr) != (new_rs == nullptr)) {
        fail("init result differs", p, -1);
    }
    if (old_rs == nullptr) {
        return;
    }

    const int nn = (1 << p.symsize) - 1;
    const int data_symbols = nn - p.roots - p.pad;
    const int mask = nn;

    for (int pattern = 0; pattern < 8; ++pattern) {
        std::vector<unsigned char> data(data_symbols);
        std::vector<unsigned char> old_parity(p.roots, 0xa5);
        std::vector<unsigned char> new_parity(p.roots, 0x5a);
        std::vector<unsigned char> template_parity(p.roots, 0x3c);
        fill_data(data, pattern, mask);

        reference.encode(old_rs, data.data(), old_parity.data());
        candidate.encode(new_rs, data.data(), new_parity.data());
        if (old_parity != new_parity) {
            fail("parity differs", p, pattern);
        }
        if (template_encode != nullptr) {
            template_encode(new_rs, data.data(), template_parity.data());
            if (old_parity != template_parity) {
                fail("template parity differs", p, pattern);
            }
        }

        std::vector<unsigned char> expected(data);
        expected.insert(expected.end(), old_parity.begin(), old_parity.end());
        std::vector<unsigned char> old_word(expected);
        std::vector<unsigned char> new_word(expected);
        const int errors = std::min(p.roots / 2, 4);
        for (int error = 0; error < errors; ++error) {
            const size_t position =
                (static_cast<size_t>(error) * 53u + 7u) % expected.size();
            const unsigned char delta = static_cast<unsigned char>(
                (0x31u + static_cast<unsigned int>(error) * 17u) & mask);
            old_word[position] ^= delta == 0 ? 1 : delta;
            new_word[position] ^= delta == 0 ? 1 : delta;
        }

        const int old_result = reference.decode(old_rs, old_word.data(),
            nullptr, 0);
        const int new_result = candidate.decode(new_rs, new_word.data(),
            nullptr, 0);
        if (old_result != new_result || old_word != new_word ||
                old_word != expected) {
            fail("decode differs", p, pattern);
        }
    }

    reference.free(old_rs);
    candidate.free(new_rs);
}

template <int Roots>
void check_template_params(const Api& reference, const Api& candidate,
        const Params& p)
{
    if (p.roots != Roots) {
        fail("template roots differ", p, -1);
    }
    check_params(reference, candidate, p,
        encode_fixed<Roots>);
}

void check_invalid_roots(const Api& candidate)
{
    void *p = candidate.init(8, 0x11d, 0, 1, 2, 0);
    if (p == nullptr) {
        std::fprintf(stderr, "init failed for invalid-roots test\n");
        std::exit(1);
    }
    const auto& valid = *static_cast<struct rs *>(p);
    std::array<unsigned char, 253> data = {};
    constexpr std::array<unsigned char, 2> expected = {0xa5, 0xa5};

    for (int roots : {-1, valid.nn}) {
        struct rs invalid = valid;
        invalid.nroots = roots;
        std::array<unsigned char, 2> parity = expected;
        libfec_cpp::encode_rs_char_impl<libfec_cpp::kRuntimeRoots>(
            invalid, data.data(), parity.data());
        if (parity != expected) {
            std::fprintf(stderr,
                "invalid runtime roots modified parity: %d\n", roots);
            std::exit(1);
        }
    }

    candidate.free(p);
}

void check_erasures(const Api& reference, const Api& candidate,
        const Params& p, int erasure_count, int unknown_errors)
{
    void *old_rs = reference.init(p.symsize, p.gfpoly, p.fcr, p.prim,
        p.roots, p.pad);
    void *new_rs = candidate.init(p.symsize, p.gfpoly, p.fcr, p.prim,
        p.roots, p.pad);
    if (old_rs == nullptr || new_rs == nullptr) {
        fail("erasure init failed", p, -1);
    }

    const int nn = (1 << p.symsize) - 1;
    const int data_symbols = nn - p.roots - p.pad;
    const int mask = nn;
    std::vector<unsigned char> expected(data_symbols);
    std::vector<unsigned char> parity(p.roots);
    fill_data(expected, 7, mask);
    reference.encode(old_rs, expected.data(), parity.data());
    expected.insert(expected.end(), parity.begin(), parity.end());

    std::vector<unsigned char> old_word(expected);
    std::vector<unsigned char> new_word(expected);
    std::vector<int> old_erasures(p.roots, -1);
    std::vector<int> new_erasures(p.roots, -1);
    for (int i = 0; i < erasure_count; ++i) {
        const int position = static_cast<int>(
            (static_cast<size_t>(i) * 71u + 5u) % expected.size());
        old_erasures[i] = position;
        new_erasures[i] = position;
        const unsigned char delta = static_cast<unsigned char>(
            (0x29u + static_cast<unsigned int>(i) * 13u) & mask);
        old_word[position] ^= delta == 0 ? 1 : delta;
        new_word[position] ^= delta == 0 ? 1 : delta;
    }
    for (int i = 0; i < unknown_errors; ++i) {
        const size_t position =
            (static_cast<size_t>(i) * 67u + 37u) % expected.size();
        const unsigned char delta = static_cast<unsigned char>(
            (0x53u + static_cast<unsigned int>(i) * 19u) & mask);
        old_word[position] ^= delta == 0 ? 1 : delta;
        new_word[position] ^= delta == 0 ? 1 : delta;
    }

    const int old_result = reference.decode(old_rs, old_word.data(),
        old_erasures.data(), erasure_count);
    const int new_result = candidate.decode(new_rs, new_word.data(),
        new_erasures.data(), erasure_count);
    if (old_result != new_result || old_word != new_word ||
            old_word != expected || old_erasures != new_erasures) {
        fail("erasure decode differs", p, erasure_count);
    }

    reference.free(old_rs);
    candidate.free(new_rs);
}

void check_uncorrectable(const Api& reference, const Api& candidate)
{
    const Params p = {8, 0x11d, 0, 1, 2, 0};
    void *old_rs = reference.init(8, 0x11d, 0, 1, 2, 0);
    void *new_rs = candidate.init(8, 0x11d, 0, 1, 2, 0);
    if (old_rs == nullptr || new_rs == nullptr) {
        fail("uncorrectable init failed", p, -1);
    }

    std::vector<unsigned char> expected(253);
    std::array<unsigned char, 2> parity = {};
    fill_data(expected, 6, 255);
    reference.encode(old_rs, expected.data(), parity.data());
    expected.insert(expected.end(), parity.begin(), parity.end());
    std::vector<unsigned char> old_word(expected);
    std::vector<unsigned char> new_word(expected);
    old_word[3] ^= 0x41;
    old_word[193] ^= 0x82;
    new_word[3] ^= 0x41;
    new_word[193] ^= 0x82;

    const int old_result = reference.decode(old_rs, old_word.data(),
        nullptr, 0);
    const int new_result = candidate.decode(new_rs, new_word.data(),
        nullptr, 0);
    if (old_result != new_result || old_word != new_word) {
        fail("uncorrectable decode differs", p, -1);
    }

    reference.free(old_rs);
    candidate.free(new_rs);
}

void check_zero_roots(const Api& candidate)
{
    void *rs = candidate.init(8, 0x11d, 0, 1, 0, 0);
    if (rs == nullptr) {
        std::fprintf(stderr, "zero-roots init failed\n");
        std::exit(1);
    }
    std::array<unsigned char, 255> data = {};
    const auto expected = data;
    std::array<unsigned char, 1> parity = {0xa5};
    candidate.encode(rs, data.data(), parity.data());
    const int result = candidate.decode(rs, data.data(), nullptr, 0);
    if (result != 0 || data != expected || parity[0] != 0xa5) {
        std::fprintf(stderr, "zero-roots behavior differs\n");
        std::exit(1);
    }
    candidate.free(rs);
}

}  // namespace

int main()
{
    const Api reference = load_api(REFERENCE_LIBFEC);
    const Api candidate = load_api(NEW_LIBFEC);
    check_invalid_roots(candidate);
    check_zero_roots(candidate);
    for (int root = 1; root < 255; ++root) {
        check_params(reference, candidate, {8, 0x11d, 0, 1, root, 0});
        if (root < 128 && root % 7 == 0) {
            check_params(reference, candidate,
                {8, 0x11d, 17, 1, root, 3});
        }
    }
    check_template_params<1>(reference, candidate,
        {8, 0x11d, 0, 1, 1, 0});
    check_template_params<2>(reference, candidate,
        {8, 0x11d, 0, 1, 2, 0});
    check_template_params<4>(reference, candidate,
        {8, 0x11d, 0, 1, 4, 0});
    check_template_params<8>(reference, candidate,
        {8, 0x11d, 0, 1, 8, 0});
    check_template_params<16>(reference, candidate,
        {8, 0x11d, 0, 1, 16, 0});
    check_template_params<32>(reference, candidate,
        {8, 0x11d, 0, 1, 32, 0});
    check_template_params<64>(reference, candidate,
        {8, 0x11d, 0, 1, 64, 0});
    check_template_params<128>(reference, candidate,
        {8, 0x11d, 0, 1, 128, 0});
    check_template_params<254>(reference, candidate,
        {8, 0x11d, 0, 1, 254, 0});

    check_template_params<32>(reference, candidate,
        {8, 0x187, 112, 11, 32, 0});
    check_template_params<16>(reference, candidate,
        {7, 0x89, 0, 1, 16, 7});
    check_template_params<8>(reference, candidate,
        {6, 0x43, 0, 1, 8, 3});
    check_template_params<4>(reference, candidate,
        {5, 0x25, 0, 1, 4, 2});
    check_template_params<2>(reference, candidate,
        {4, 0x13, 0, 1, 2, 1});
    check_template_params<2>(reference, candidate,
        {3, 0x0b, 0, 1, 2, 0});
    check_template_params<1>(reference, candidate,
        {2, 0x07, 0, 1, 1, 0});

    check_erasures(reference, candidate,
        {8, 0x11d, 0, 1, 4, 0}, 4, 0);
    check_erasures(reference, candidate,
        {8, 0x11d, 0, 1, 8, 3}, 2, 3);
    check_erasures(reference, candidate,
        {7, 0x89, 0, 1, 8, 7}, 3, 2);
    check_uncorrectable(reference, candidate);

    const std::array<Params, 8> invalid = {{
        {-1, 0x11d, 0, 1, 2, 0},
        {9, 0x11d, 0, 1, 2, 0},
        {8, 0x11d, -1, 1, 2, 0},
        {8, 0x11d, 256, 1, 2, 0},
        {8, 0x11d, 0, 0, 2, 0},
        {8, 0x11d, 0, 256, 2, 0},
        {8, 0x11d, 0, 1, 255, 0},
        {8, 0x11d, 0, 1, 2, 253},
    }};
    for (const Params& p : invalid) {
        check_params(reference, candidate, p);
    }

    dlclose(candidate.library);
    dlclose(reference.library);
    std::puts("all differential checks passed");
    return 0;
}
