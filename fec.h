/* Minimal libfec-compatible API for the general-purpose RS byte codec.
 *
 * Copyright 2004, Phil Karn, KA9Q
 * Copyright 2026, libfec-cpp contributors
 * May be used under the terms of the GNU Lesser General Public License (LGPL)
 */

#ifndef LIBFEC_CPP_FEC_H
#define LIBFEC_CPP_FEC_H

#ifdef __cplusplus
extern "C" {
#endif

void *init_rs_char(int symsize, int gfpoly, int fcr, int prim,
        int nroots, int pad);
void encode_rs_char(void *rs, unsigned char *data, unsigned char *parity);
int decode_rs_char(void *rs, unsigned char *data, int *eras_pos,
        int no_eras);
void free_rs_char(void *rs);

#ifdef __cplusplus
}
#endif

#endif
