#ifndef NXK_SHA256_H
#define NXK_SHA256_H
#include <stdint.h>
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; uint32_t n; } nxk_sha256_t;
void nxk_sha256_init(nxk_sha256_t *c);
void nxk_sha256_update(nxk_sha256_t *c, const void *d, uint32_t n);
void nxk_sha256_final(nxk_sha256_t *c, uint8_t out[32]);
void nxk_sha256(const void *d, uint32_t n, uint8_t out[32]);
#endif
