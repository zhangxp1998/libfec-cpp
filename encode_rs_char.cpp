/* Reed-Solomon encoder
 * Copyright 2002, Phil Karn, KA9Q
 * Copyright 2026, libfec-cpp contributors
 * May be used under the terms of the GNU Lesser General Public License (LGPL)
 */

#include <array>
#include <cstring>

#include "char.h"
#include "rs-common.h"

namespace {
constexpr int kMaxSymbols = 255;
}  // namespace

extern "C" void encode_rs_char(void *p, unsigned char *data,
        unsigned char *parity)
{
    auto *rs = static_cast<struct rs *>(p);
    const int data_symbols = rs->nn - rs->nroots - rs->pad;
    std::array<unsigned char, kMaxSymbols> window;

    if (rs->nroots == 0) {
        return;
    }

    std::memset(window.data(), 0, static_cast<size_t>(rs->nroots));

    for (int symbol = 0; symbol < data_symbols; ++symbol) {
        unsigned char *current = window.data() + symbol;
        const unsigned char feedback = data[symbol] ^ current[0];
        const unsigned char *products =
            rs->encode_lut + feedback * rs->nroots;

        for (int root = 1; root < rs->nroots; ++root) {
            current[root] ^= products[root - 1];
        }
        current[rs->nroots] = products[rs->nroots - 1];
    }

    std::memcpy(parity, window.data() + data_symbols,
        static_cast<size_t>(rs->nroots));
}
