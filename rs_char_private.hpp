/* Private state shared by the RS byte codec and fixed-roots encoder templates.
 * This layout is not part of the public C ABI.
 */

#ifndef LIBFEC_CPP_RS_CHAR_PRIVATE_HPP
#define LIBFEC_CPP_RS_CHAR_PRIVATE_HPP

struct rs {
    int mm;
    int nn;
    unsigned char *alpha_to;
    unsigned char *index_of;
    unsigned char *genpoly;
    int nroots;
    int fcr;
    int prim;
    int iprim;
    int pad;
    unsigned char *encode_lut;
};

#endif
