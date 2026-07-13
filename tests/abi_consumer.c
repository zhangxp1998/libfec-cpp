#include <fec.h>

#include <stddef.h>
#include <string.h>

int main(void)
{
    unsigned char data[255] = {0};
    unsigned char original[255] = {0};
    void *rs = init_rs_char(8, 0x11d, 0, 1, 2, 0);

    if (rs == NULL) {
        return 1;
    }

    for (size_t i = 0; i < 253; ++i) {
        data[i] = (unsigned char)(i * 37u + 11u);
    }
    encode_rs_char(rs, data, data + 253);
    memcpy(original, data, sizeof(data));

    data[17] ^= 0x5a;
    if (decode_rs_char(rs, data, NULL, 0) != 1 ||
            memcmp(data, original, sizeof(data)) != 0) {
        free_rs_char(rs);
        return 2;
    }

    free_rs_char(rs);
    return 0;
}
