/* Reed-Solomon encoder implementation shared by the runtime and fixed-roots
 * entry points.
 *
 * Copyright 2002, Phil Karn, KA9Q
 * Copyright 2026, libfec-cpp contributors
 * May be used under the terms of the GNU Lesser General Public License (LGPL)
 */

#ifndef ENCODE_RS_CHAR_IMPL_HPP
#define ENCODE_RS_CHAR_IMPL_HPP

#include <array>
#include <cassert>
#include <cstddef>
#include <cstring>

#include "char.h"
#include "rs-common.h"

namespace libfec_cpp {

constexpr int kRuntimeRoots = 0;
constexpr int kMaxSymbols = 255;

template <int Roots>
static void encode_rs_char_impl(void *p, unsigned char *data,
        unsigned char *parity)
{
    static_assert(Roots >= kRuntimeRoots && Roots < kMaxSymbols);

    auto *rs = static_cast<struct rs *>(p);
    const int roots = Roots == kRuntimeRoots ? rs->nroots : Roots;
    const int data_symbols = rs->nn - roots - rs->pad;
    std::array<unsigned char, kMaxSymbols> window;

    if constexpr (Roots != kRuntimeRoots) {
        assert(rs->nroots == Roots);
    }
    if (roots == 0) {
        return;
    }

    std::memset(window.data(), 0, static_cast<size_t>(roots));

    for (int symbol = 0; symbol < data_symbols; ++symbol) {
        unsigned char *current = window.data() + symbol;
        const unsigned char feedback = data[symbol] ^ current[0];
        const unsigned char *products = rs->encode_lut + feedback * roots;

        for (int root = 1; root < roots; ++root) {
            current[root] ^= products[root - 1];
        }
        current[roots] = products[roots - 1];
    }

    std::memcpy(parity, window.data() + data_symbols,
        static_cast<size_t>(roots));
}

template <int Roots>
static void encode_rs_char_fixed(void *p, unsigned char *data,
        unsigned char *parity)
{
    static_assert(Roots > kRuntimeRoots && Roots < kMaxSymbols);
    encode_rs_char_impl<Roots>(p, data, parity);
}

}  // namespace libfec_cpp

#endif
