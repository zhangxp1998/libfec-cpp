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
#include <cstddef>
#include <cstring>

#include "char.h"
#include "rs-common.h"

namespace libfec_cpp {

constexpr int kRuntimeRoots = 0;
constexpr int kMaxSymbols = 255;

template <int Roots>
static void encode_rs_char_impl(const struct rs& state, unsigned char *data,
        unsigned char *parity)
{
    static_assert(Roots >= kRuntimeRoots && Roots < kMaxSymbols);

    if (state.nroots < 0 || state.nroots >= state.nn || state.pad < 0 ||
            state.pad >= state.nn - state.nroots) {
        return;
    }
    if constexpr (Roots != kRuntimeRoots) {
        if (state.nroots != Roots) {
            return;
        }
    }
    const size_t roots = Roots == kRuntimeRoots ?
        static_cast<size_t>(state.nroots) : static_cast<size_t>(Roots);
    if (roots == 0) {
        return;
    }
    const int data_symbols = state.nn - state.nroots - state.pad;
    std::array<unsigned char, kMaxSymbols> window;

    std::memset(window.data(), 0, roots);

    for (int symbol = 0; symbol < data_symbols; ++symbol) {
        unsigned char *current = window.data() + symbol;
        const unsigned char feedback = data[symbol] ^ current[0];
        const unsigned char *products =
            state.encode_lut + feedback * roots;

        for (size_t root = 1; root < roots; ++root) {
            current[root] ^= products[root - 1];
        }
        current[roots] = products[roots - 1];
    }

    std::memcpy(parity, window.data() + data_symbols, roots);
}

template <int Roots>
static void encode_rs_char_fixed(const struct rs& state, unsigned char *data,
        unsigned char *parity)
{
    static_assert(Roots > kRuntimeRoots && Roots < kMaxSymbols);
    encode_rs_char_impl<Roots>(state, data, parity);
}

}  // namespace libfec_cpp

#endif
