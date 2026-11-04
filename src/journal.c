#include "journal.h"
#include "sha256.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LINE_MAX_OF 4096

static int unhex(const char *s, uint8_t *out, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned v;
        if (sscanf(s + 2*i, "%2x", &v) != 1) return -1;
        out[i] = (uint8_t)v;
    }
    return 0;
}

/* Split a journal line into body (rebuilt with closing brace) and the prev/hash/sig hex fields. */
static int split_line(const char *line, char *body, size_t cap, char prev[65], char hash[65], char sig[65]) {
    const char *p = strstr(line, ",\"prev\":\"");
    if (!p) return -1;
    size_t blen = (size_t)(p - line);
    if (blen + 2 > cap) return -1;
    memcpy(body, line, blen);
    body[blen] = '}'; body[blen+1] = 0;
    if (sscanf(p, ",\"prev\":\"%64[0-9a-f]\",\"hash\":\"%64[0-9a-f]\",\"sig\":\"%64[0-9a-f]\"}", prev, hash, sig) != 3) return -1;
    return 0;
}

static void chain_hash(const uint8_t prev[32], const char *body, uint8_t out[32]) {
    of_sha256_ctx c;
    of_sha256_init(&c);
    of_sha256_update(&c, prev, 32);
    of_sha256_update(&c, body, strlen(body));
    of_sha256_final(&c, out);
}

int of_load_key(const char *path, uint8_t key[32]) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(key, 1, 32, f);
    fclose(f);
    return n == 32 ? 0 : -1;
}

int of_journal_open(of_journal *j, const char *path, const uint8_t key[32], int fsync_every) {
    memset(j, 0, sizeof *j);
    memcpy(j->key, key, 32);
    j->fsync_every = fsync_every;
    /* resume the chain from the last line if the file exists */
    FILE *r = fopen(path, "r");
    if (r) {
        char line[LINE_MAX_OF], last[LINE_MAX_OF] = "";
        while (fgets(line, sizeof line, r)) if (line[0] == '{') strcpy(last, line);
        fclose(r);
        if (last[0]) {
            char body[LINE_MAX_OF], prev[65], hash[65], sig[65];
            unsigned long long seq = 0;
            if (split_line(last, body, sizeof body, prev, hash, sig) != 0 || sscanf(last, "{\"seq\":%llu", &seq) != 1) return -2;
            if (unhex(hash, j->prev, 32) != 0) return -2;
            j->seq = seq + 1;
        }
    }
    j->fp = fopen(path, "a");
    return j->fp ? 0 : -1;
}

int of_journal_append(of_journal *j, uint64_t t_mono_ns, uint64_t rx_lat_ns, const char *src, const char *frame_json) {
    char body[LINE_MAX_OF];
    int n = snprintf(body, sizeof body, "{\"seq\":%llu,\"t_mono_ns\":%llu,\"rx_lat_ns\":%llu,\"src\":\"%s\",\"frame\":%s}",
                     (unsigned long long)j->seq, (unsigned long long)t_mono_ns, (unsigned long long)rx_lat_ns, src, frame_json);
    if (n < 0 || (size_t)n >= sizeof body) return -1;
    uint8_t h[32], s[32];
    chain_hash(j->prev, body, h);
    of_hmac_sha256(j->key, 32, h, 32, s);
    char ph[65], hh[65], sh[65];
    of_hex(j->prev, 32, ph); of_hex(h, 32, hh); of_hex(s, 32, sh);
    body[n-1] = 0; /* drop closing brace, then append chain fields */
    if (fprintf(j->fp, "%s,\"prev\":\"%s\",\"hash\":\"%s\",\"sig\":\"%s\"}\n", body, ph, hh, sh) < 0) return -1;
    fflush(j->fp);
    memcpy(j->prev, h, 32);
    j->seq++;
    if (j->fsync_every > 0 && j->seq % (uint64_t)j->fsync_every == 0) fsync(fileno(j->fp));
    return 0;
}

void of_journal_close(of_journal *j) {
    if (j->fp) { fflush(j->fp); fsync(fileno(j->fp)); fclose(j->fp); j->fp = NULL; }
}

long of_journal_verify(const char *path, const uint8_t key[32], char *why, size_t whycap) {
    FILE *f = fopen(path, "r");
    if (!f) { snprintf(why, whycap, "cannot open: %s", strerror(errno)); return -1; }
    char line[LINE_MAX_OF], body[LINE_MAX_OF], prev[65], hash[65], sig[65];
    uint8_t expect_prev[32] = {0}, h[32], s[32], given[32];
    long lineno = 0, ok = 0;
    unsigned long long want_seq = 0;
    while (fgets(line, sizeof line, f)) {
        lineno++;
        line[strcspn(line, "\n")] = 0;
        if (!line[0]) continue;
        unsigned long long seq;
        if (split_line(line, body, sizeof body, prev, hash, sig) != 0 || sscanf(line, "{\"seq\":%llu", &seq) != 1) {
            snprintf(why, whycap, "line %ld: malformed", lineno); fclose(f); return -lineno;
        }
        if (ok == 0) { want_seq = seq; if (unhex(prev, expect_prev, 32)) { fclose(f); return -lineno; } }
        if (seq != want_seq) { snprintf(why, whycap, "line %ld: seq %llu, expected %llu (gap or reorder)", lineno, seq, want_seq); fclose(f); return -lineno; }
        uint8_t p[32];
        unhex(prev, p, 32);
        if (memcmp(p, expect_prev, 32) != 0) { snprintf(why, whycap, "line %ld: prev does not match previous hash", lineno); fclose(f); return -lineno; }
        chain_hash(p, body, h);
        unhex(hash, given, 32);
        if (memcmp(h, given, 32) != 0) { snprintf(why, whycap, "line %ld: content hash mismatch (edited entry)", lineno); fclose(f); return -lineno; }
        of_hmac_sha256(key, 32, h, 32, s);
        unhex(sig, given, 32);
        if (memcmp(s, given, 32) != 0) { snprintf(why, whycap, "line %ld: signature mismatch (wrong device key)", lineno); fclose(f); return -lineno; }
        memcpy(expect_prev, h, 32);
        want_seq = seq + 1;
        ok++;
    }
    fclose(f);
    snprintf(why, whycap, "ok");
    return ok;
}
