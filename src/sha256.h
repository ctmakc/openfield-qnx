/* Minimal SHA-256 and HMAC-SHA256 (FIPS 180-4, RFC 2104). Public domain style, no deps. */
#ifndef OF_SHA256_H
#define OF_SHA256_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t h[8];
    uint64_t len;
    uint8_t buf[64];
    size_t used;
} of_sha256_ctx;

void of_sha256_init(of_sha256_ctx *c);
void of_sha256_update(of_sha256_ctx *c, const void *data, size_t n);
void of_sha256_final(of_sha256_ctx *c, uint8_t out[32]);
void of_sha256(const void *data, size_t n, uint8_t out[32]);
void of_hmac_sha256(const uint8_t *key, size_t klen, const void *msg, size_t n, uint8_t out[32]);
void of_hex(const uint8_t *in, size_t n, char *out); /* out needs 2n+1 */

#endif
