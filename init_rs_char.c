/* Initialize a RS codec
 *
 * Copyright 2002 Phil Karn, KA9Q
 * May be used under the terms of the GNU Lesser General Public License (LGPL)
 */
#include <stdlib.h>
#include <string.h>

#include "char.h"
#include "rs-common.h"

void free_rs_char(void *p){
  struct rs *rs = (struct rs *)p;

  free(rs->encode_lut);
  free(rs->alpha_to);
  free(rs->index_of);
  free(rs->genpoly);
  free(rs);
}

/* Initialize a Reed-Solomon codec
 * symsize = symbol size, bits
 * gfpoly = Field generator polynomial coefficients
 * fcr = first root of RS code generator polynomial, index form
 * prim = primitive element to generate polynomial roots
 * nroots = RS code generator polynomial degree (number of roots)
 * pad = padding bytes at front of shortened block
 */
void *init_rs_char(int symsize,int gfpoly,int fcr,int prim,
	int nroots,int pad){
  struct rs *rs;

#include "init_rs.h"

  if(rs != NULL && rs->nroots > 0){
    int feedback,root;

    rs->encode_lut = (data_t *)malloc(
      (rs->nn + 1) * rs->nroots * sizeof(data_t));
    if(rs->encode_lut == NULL){
      free_rs_char(rs);
      return NULL;
    }

    memset(rs->encode_lut,0,rs->nroots * sizeof(data_t));
    for(feedback=1;feedback<=rs->nn;feedback++){
      data_t *row = rs->encode_lut + feedback * rs->nroots;
      int feedback_log = rs->index_of[feedback];

      for(root=1;root<rs->nroots;root++)
        row[root-1] = rs->alpha_to[modnn(rs,feedback_log +
          rs->genpoly[rs->nroots-root])];
      row[rs->nroots-1] = rs->alpha_to[modnn(rs,feedback_log +
        rs->genpoly[0])];
    }
  }

  return rs;
}
