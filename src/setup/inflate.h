#ifndef LDH_INFLATE_H
#define LDH_INFLATE_H
#include <stddef.h>
int raw_inflate(unsigned char *dest, size_t destlen, size_t *outlen, const unsigned char *src, size_t srclen);
int zlib_inflate(unsigned char *dest, size_t destlen, size_t *outlen, const unsigned char *src, size_t srclen);
unsigned long crc32_buf(unsigned long crc, const unsigned char *p, size_t n);
#endif
