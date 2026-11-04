/* Host/target self-test: SHA-256 vectors, HMAC RFC 4231 case 2, MAVLink CRC vs the Python
 * reference, journal chain + tamper detection. Runs on Linux and on QNX 8.0 (QEMU). */
#include "../src/journal.h"
#include "../src/mavlink_min.h"
#include "../src/sha256.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int fails = 0;
#define CHECK(c, msg) do { if (c) printf("ok   %s\n", msg); else { printf("FAIL %s\n", msg); fails++; } } while (0)

int main(void) {
    uint8_t h[32]; char hex[65];
    of_sha256("abc", 3, h); of_hex(h, 32, hex);
    CHECK(!strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "sha256(abc)");
    of_sha256("", 0, h); of_hex(h, 32, hex);
    CHECK(!strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"), "sha256(empty)");
    of_hmac_sha256((const uint8_t *)"Jefe", 4, "what do ya want for nothing?", 28, h); of_hex(h, 32, hex);
    CHECK(!strcmp(hex, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"), "hmac-sha256 RFC4231 #2");

    /* HEARTBEAT v1 frame produced by OpenField backend/mavlink_wire.encode_heartbeat(seq=7) */
    const uint8_t hb[] = {0xfe,0x09,0x07,0x01,0x01,0x00,0x00,0x00,0x00,0x00,0x02,0x03,0x51,0x04,0x03,0xfa,0xad};
    of_mav_frame f; const char *err = NULL;
    int rc = of_mav_parse(hb, sizeof hb, &f, &err);
    CHECK(rc == 0 && f.msgid == 0 && f.seq == 7, "parse HEARTBEAT v1 (python reference bytes)");
    uint8_t enc[300];
    uint8_t pl[28] = {0}; pl[0] = 0xe8; pl[1] = 0x03; /* time_boot_ms = 1000 */
    size_t n = of_mav_encode(2, 33, pl, 28, 9, 1, 1, enc);
    CHECK(of_mav_parse(enc, n, &f, &err) == 0 && f.version == 2 && f.payload_len == 2, "v2 encode/parse with trailing-zero trim");
    enc[n-1] ^= 0xff;
    CHECK(of_mav_parse(enc, n, &f, &err) != 0 && !strcmp(err, "CRC mismatch"), "corrupted CRC rejected");

    uint8_t key[32]; for (int i = 0; i < 32; i++) key[i] = (uint8_t)i;
    const char *path = "selftest-journal.jsonl";
    unlink(path);
    of_journal j;
    CHECK(of_journal_open(&j, path, key, 0) == 0, "journal open");
    for (int i = 0; i < 5; i++) of_journal_append(&j, 1000 + i, 10, "test", "{\"msg\":\"TEST\"}");
    of_journal_close(&j);
    CHECK(of_journal_open(&j, path, key, 0) == 0 && j.seq == 5, "journal resumes chain after reopen");
    of_journal_append(&j, 2000, 10, "test", "{\"msg\":\"AFTER_REOPEN\"}");
    of_journal_close(&j);
    char why[160];
    CHECK(of_journal_verify(path, key, why, sizeof why) == 6, "journal verifies (6 entries)");
    uint8_t bad[32]; memcpy(bad, key, 32); bad[0] ^= 1;
    CHECK(of_journal_verify(path, bad, why, sizeof why) < 0, "wrong key detected");
    /* tamper: change one digit in line 3 */
    FILE *fp = fopen(path, "r+"); char buf[8192]; size_t len = fread(buf, 1, sizeof buf - 1, fp); buf[len] = 0;
    char *third = strchr(strchr(buf, '\n') + 1, '\n') + 1; char *t = strstr(third, "\"t_mono_ns\":100"); t[15] = '9';
    rewind(fp); fwrite(buf, 1, len, fp); fclose(fp);
    long r = of_journal_verify(path, key, why, sizeof why);
    CHECK(r == -3, "edited entry on line 3 detected");
    printf("%s (%s)\n", fails ? "SELFTEST FAILED" : "SELFTEST PASSED", why);
    unlink(path);
    return fails ? 1 : 0;
}
