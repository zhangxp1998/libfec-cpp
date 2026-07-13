/* Reed-Solomon encoder
 * Copyright 2002, Phil Karn, KA9Q
 * Copyright 2026, libfec-cpp contributors
 * May be used under the terms of the GNU Lesser General Public License (LGPL)
 */

#include "encode_rs_char_impl.hpp"

extern "C" void encode_rs_char(void *p, unsigned char *data,
        unsigned char *parity)
{
    const auto& state = *static_cast<struct rs *>(p);
    libfec_cpp::encode_rs_char_impl<libfec_cpp::kRuntimeRoots>(
        state, data, parity);
}
