#include "string.h"

void *
memcpy(void *dst, const void *src, size_t len)
{
    unsigned char *out = dst;
    const unsigned char *in = src;
    for (size_t i = 0; i < len; i++)
        out[i] = in[i];
    return dst;
}

void *
memset(void *dst, int value, size_t len)
{
    unsigned char *p = dst;
    while (len-- != 0)
        *p++ = (unsigned char)value;
    return dst;
}
