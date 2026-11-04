/* Append-only, hash-chained, HMAC-signed evidence journal (JSON Lines).
 *
 * Each line: {"seq":N,"t_mono_ns":T,"rx_lat_ns":L,"src":"ip:port","frame":{...},"prev":"<hex>","hash":"<hex>","sig":"<hex>"}
 *   hash = SHA-256(prev_hash_bytes || canonical body without prev/hash/sig)
 *   sig  = HMAC-SHA256(device_key, hash_bytes)
 * Tampering with any line breaks every later hash; removing the key breaks every signature.
 * The format matches the OpenField evidence pack so the server-side verifier can replay it. */
#ifndef OF_JOURNAL_H
#define OF_JOURNAL_H
#include <stdint.h>
#include <stdio.h>

typedef struct {
    FILE *fp;
    uint64_t seq;
    uint8_t prev[32];
    uint8_t key[32];
    int fsync_every;   /* fsync after N entries (0 = never) */
} of_journal;

int of_journal_open(of_journal *j, const char *path, const uint8_t key[32], int fsync_every);
int of_journal_append(of_journal *j, uint64_t t_mono_ns, uint64_t rx_lat_ns, const char *src, const char *frame_json);
void of_journal_close(of_journal *j);

/* Verify a journal file. Returns number of valid entries, or -(line number) of the first bad line. */
long of_journal_verify(const char *path, const uint8_t key[32], char *why, size_t whycap);

int of_load_key(const char *path, uint8_t key[32]);

#endif
