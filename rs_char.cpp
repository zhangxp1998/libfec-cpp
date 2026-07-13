/* General-purpose Reed-Solomon codec for 8-bit symbols.
 *
 * Copyright 2002-2004 Phil Karn, KA9Q
 * Copyright 2026, libfec-cpp contributors
 * May be used under the terms of the GNU Lesser General Public License (LGPL)
 */

#include <cstddef>
#include <cstdlib>
#include <cstring>

#include "fec.h"
#include "encode_rs_char_impl.hpp"

namespace {

using symbol = unsigned char;

constexpr int kMaxSymbols = 255;
constexpr int kDegLambdaZero = -1;
constexpr int kImpossibleErrorPosition = -2;
constexpr int kDegLambdaMismatch = -3;
constexpr int kNotACodeword = -4;

int mod_nn(const rs& state, int value)
{
    while (value >= state.nn) {
        value -= state.nn;
        value = (value >> state.mm) + (value & state.nn);
    }
    return value;
}

void release(rs *state)
{
    std::free(state->encode_lut);
    std::free(state->alpha_to);
    std::free(state->index_of);
    std::free(state->genpoly);
    std::free(state);
}

}  // namespace

extern "C" void free_rs_char(void *p)
{
    release(static_cast<rs *>(p));
}

extern "C" void *init_rs_char(int symsize, int gfpoly, int fcr, int prim,
        int nroots, int pad)
{
    if (symsize < 0 || symsize > 8 * static_cast<int>(sizeof(symbol))) {
        return nullptr;
    }

    const int symbol_values = 1 << symsize;
    if (fcr < 0 || fcr >= symbol_values || prim <= 0 ||
            prim >= symbol_values || nroots < 0 || nroots >= symbol_values ||
            pad < 0 || pad >= symbol_values - 1 - nroots) {
        return nullptr;
    }

    auto *state = static_cast<rs *>(std::calloc(1, sizeof(rs)));
    if (state == nullptr) {
        return nullptr;
    }

    state->mm = symsize;
    state->nn = symbol_values - 1;
    state->pad = pad;
    state->alpha_to = static_cast<symbol *>(
        std::malloc(static_cast<std::size_t>(symbol_values) * sizeof(symbol)));
    state->index_of = static_cast<symbol *>(
        std::malloc(static_cast<std::size_t>(symbol_values) * sizeof(symbol)));
    if (state->alpha_to == nullptr || state->index_of == nullptr) {
        release(state);
        return nullptr;
    }

    state->index_of[0] = static_cast<symbol>(state->nn);
    state->alpha_to[state->nn] = 0;
    int sr = 1;
    for (int i = 0; i < state->nn; ++i) {
        state->index_of[sr] = static_cast<symbol>(i);
        state->alpha_to[i] = static_cast<symbol>(sr);
        sr <<= 1;
        if ((sr & symbol_values) != 0) {
            sr ^= gfpoly;
        }
        sr &= state->nn;
    }
    if (sr != 1) {
        release(state);
        return nullptr;
    }

    state->genpoly = static_cast<symbol *>(std::malloc(
        static_cast<std::size_t>(nroots + 1) * sizeof(symbol)));
    if (state->genpoly == nullptr) {
        release(state);
        return nullptr;
    }

    state->fcr = fcr;
    state->prim = prim;
    state->nroots = nroots;

    int iprim = 1;
    while (iprim % prim != 0) {
        iprim += state->nn;
    }
    state->iprim = iprim / prim;

    state->genpoly[0] = 1;
    int root = fcr * prim;
    for (int i = 0; i < nroots; ++i, root += prim) {
        state->genpoly[i + 1] = 1;
        for (int j = i; j > 0; --j) {
            if (state->genpoly[j] != 0) {
                state->genpoly[j] = state->genpoly[j - 1] ^
                    state->alpha_to[mod_nn(*state,
                        state->index_of[state->genpoly[j]] + root)];
            } else {
                state->genpoly[j] = state->genpoly[j - 1];
            }
        }
        state->genpoly[0] = state->alpha_to[mod_nn(*state,
            state->index_of[state->genpoly[0]] + root)];
    }
    for (int i = 0; i <= nroots; ++i) {
        state->genpoly[i] = state->index_of[state->genpoly[i]];
    }

    if (nroots > 0) {
        const std::size_t lut_size =
            static_cast<std::size_t>(symbol_values) *
            static_cast<std::size_t>(nroots);
        state->encode_lut = static_cast<symbol *>(
            std::malloc(lut_size * sizeof(symbol)));
        if (state->encode_lut == nullptr) {
            release(state);
            return nullptr;
        }

        std::memset(state->encode_lut, 0,
            static_cast<std::size_t>(nroots) * sizeof(symbol));
        for (int feedback = 1; feedback <= state->nn; ++feedback) {
            symbol *row = state->encode_lut +
                static_cast<std::size_t>(feedback) *
                static_cast<std::size_t>(nroots);
            const int feedback_log = state->index_of[feedback];
            for (int r = 1; r < nroots; ++r) {
                row[r - 1] = state->alpha_to[mod_nn(*state, feedback_log +
                    state->genpoly[nroots - r])];
            }
            row[nroots - 1] = state->alpha_to[mod_nn(*state, feedback_log +
                state->genpoly[0])];
        }
    }

    return state;
}

extern "C" void encode_rs_char(void *p, unsigned char *data,
        unsigned char *parity)
{
    const auto& state = *static_cast<rs *>(p);
    libfec_cpp::encode_rs_char_impl<libfec_cpp::kRuntimeRoots>(
        state, data, parity);
}

extern "C" int decode_rs_char(void *p, unsigned char *data, int *eras_pos,
        int no_eras)
{
    const auto& state = *static_cast<rs *>(p);
    const int roots_count = state.nroots;
    if (roots_count == 0) {
        return 0;
    }

    symbol lambda[kMaxSymbols + 1] = {};
    symbol syndromes[kMaxSymbols] = {};
    symbol syndrome_indices[kMaxSymbols] = {};
    symbol b[kMaxSymbols + 1] = {};
    symbol t[kMaxSymbols + 1] = {};
    symbol omega[kMaxSymbols + 1] = {};
    symbol roots[kMaxSymbols] = {};
    symbol reg[kMaxSymbols + 1] = {};
    symbol locations[kMaxSymbols] = {};

    for (int i = 0; i < roots_count; ++i) {
        syndromes[i] = data[0];
    }
    for (int j = 1; j < state.nn - state.pad; ++j) {
        for (int i = 0; i < roots_count; ++i) {
            if (syndromes[i] == 0) {
                syndromes[i] = data[j];
            } else {
                syndromes[i] = data[j] ^ state.alpha_to[mod_nn(state,
                    state.index_of[syndromes[i]] +
                    (state.fcr + i) * state.prim)];
            }
        }
    }

    int syndrome_error = 0;
    for (int i = 0; i < roots_count; ++i) {
        syndrome_error |= syndromes[i];
        syndrome_indices[i] = state.index_of[syndromes[i]];
    }
    if (syndrome_error == 0) {
        return 0;
    }

    lambda[0] = 1;
    if (no_eras > 0) {
        lambda[1] = state.alpha_to[mod_nn(state,
            state.prim * (state.nn - 1 - (eras_pos[0] + state.pad)))];
        for (int i = 1; i < no_eras; ++i) {
            const symbol u = static_cast<symbol>(mod_nn(state,
                state.prim * (state.nn - 1 - (eras_pos[i] + state.pad))));
            for (int j = i + 1; j > 0; --j) {
                const symbol tmp = state.index_of[lambda[j - 1]];
                if (tmp != state.nn) {
                    lambda[j] ^= state.alpha_to[mod_nn(state, u + tmp)];
                }
            }
        }
    }
    for (int i = 0; i <= roots_count; ++i) {
        b[i] = state.index_of[lambda[i]];
    }

    int r = no_eras;
    int el = no_eras;
    while (++r <= roots_count) {
        symbol discrepancy = 0;
        for (int i = 0; i < r; ++i) {
            if (lambda[i] != 0 && syndrome_indices[r - i - 1] != state.nn) {
                discrepancy ^= state.alpha_to[mod_nn(state,
                    state.index_of[lambda[i]] +
                    syndrome_indices[r - i - 1])];
            }
        }
        discrepancy = state.index_of[discrepancy];
        if (discrepancy == state.nn) {
            std::memmove(&b[1], b,
                static_cast<std::size_t>(roots_count) * sizeof(symbol));
            b[0] = static_cast<symbol>(state.nn);
            continue;
        }

        t[0] = lambda[0];
        for (int i = 0; i < roots_count; ++i) {
            t[i + 1] = b[i] != state.nn ?
                static_cast<symbol>(lambda[i + 1] ^ state.alpha_to[mod_nn(
                    state, discrepancy + b[i])]) : lambda[i + 1];
        }
        if (2 * el <= r + no_eras - 1) {
            el = r + no_eras - el;
            for (int i = 0; i <= roots_count; ++i) {
                b[i] = lambda[i] == 0 ? static_cast<symbol>(state.nn) :
                    static_cast<symbol>(mod_nn(state,
                        state.index_of[lambda[i]] - discrepancy + state.nn));
            }
        } else {
            std::memmove(&b[1], b,
                static_cast<std::size_t>(roots_count) * sizeof(symbol));
            b[0] = static_cast<symbol>(state.nn);
        }
        std::memcpy(lambda, t,
            static_cast<std::size_t>(roots_count + 1) * sizeof(symbol));
    }

    int deg_lambda = 0;
    for (int i = 0; i <= roots_count; ++i) {
        lambda[i] = state.index_of[lambda[i]];
        if (lambda[i] != state.nn) {
            deg_lambda = i;
        }
    }
    if (deg_lambda == 0) {
        return kDegLambdaZero;
    }

    std::memcpy(&reg[1], &lambda[1],
        static_cast<std::size_t>(roots_count) * sizeof(symbol));
    int count = 0;
    int k = state.iprim - 1;
    for (int i = 1; i <= state.nn;
            ++i, k = mod_nn(state, k + state.iprim)) {
        symbol q = 1;
        for (int j = deg_lambda; j > 0; --j) {
            if (reg[j] != state.nn) {
                reg[j] = static_cast<symbol>(mod_nn(state, reg[j] + j));
                q ^= state.alpha_to[reg[j]];
            }
        }
        if (q != 0) {
            continue;
        }
        if (k < state.pad) {
            return kImpossibleErrorPosition;
        }
        roots[count] = static_cast<symbol>(i);
        locations[count] = static_cast<symbol>(k);
        if (++count == deg_lambda) {
            break;
        }
    }
    if (deg_lambda != count) {
        return kDegLambdaMismatch;
    }

    const int deg_omega = deg_lambda - 1;
    for (int i = 0; i <= deg_omega; ++i) {
        symbol tmp = 0;
        for (int j = i; j >= 0; --j) {
            if (syndrome_indices[i - j] != state.nn &&
                    lambda[j] != state.nn) {
                tmp ^= state.alpha_to[mod_nn(state,
                    syndrome_indices[i - j] + lambda[j])];
            }
        }
        omega[i] = state.index_of[tmp];
    }

    symbol *corrections = b;
    int num_corrected = 0;
    for (int j = count - 1; j >= 0; --j) {
        symbol numerator1 = 0;
        for (int i = deg_omega; i >= 0; --i) {
            if (omega[i] != state.nn) {
                numerator1 ^= state.alpha_to[mod_nn(state,
                    omega[i] + i * roots[j])];
            }
        }
        if (numerator1 == 0) {
            corrections[j] = 0;
            continue;
        }

        const symbol numerator2 = state.alpha_to[mod_nn(state,
            roots[j] * (state.fcr - 1) + state.nn)];
        symbol denominator = 0;
        const int derivative_degree =
            (deg_lambda < roots_count - 1 ? deg_lambda : roots_count - 1) & ~1;
        for (int i = derivative_degree; i >= 0; i -= 2) {
            if (lambda[i + 1] != state.nn) {
                denominator ^= state.alpha_to[mod_nn(state,
                    lambda[i + 1] + i * roots[j])];
            }
        }
        corrections[j] = state.alpha_to[mod_nn(state,
            state.index_of[numerator1] + state.index_of[numerator2] +
            state.nn - state.index_of[denominator])];
        ++num_corrected;
    }

    for (int i = 0; i < roots_count; ++i) {
        symbol tmp = 0;
        for (int j = 0; j < count; ++j) {
            if (corrections[j] != 0) {
                k = (state.fcr + i) * state.prim *
                    (state.nn - locations[j] - 1);
                tmp ^= state.alpha_to[mod_nn(state,
                    state.index_of[corrections[j]] + k)];
            }
        }
        if (tmp != syndromes[i]) {
            return kNotACodeword;
        }
    }

    for (int i = 0; i < count; ++i) {
        if (corrections[i] != 0) {
            data[locations[i] - state.pad] ^= corrections[i];
        }
    }
    if (eras_pos != nullptr) {
        int output = 0;
        for (int i = 0; i < count; ++i) {
            if (corrections[i] != 0) {
                eras_pos[output++] = locations[i] - state.pad;
            }
        }
    }

    return num_corrected;
}
