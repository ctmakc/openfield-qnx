#include "mavlink_min.h"
#include <stdio.h>
#include <string.h>

static const struct { uint32_t id; uint8_t extra; uint8_t len; const char *name; } TABLE[] = {
    {OF_MSG_HEARTBEAT, 50, 9, "HEARTBEAT"},
    {OF_MSG_SYS_STATUS, 124, 43, "SYS_STATUS"},
    {OF_MSG_GPS_RAW_INT, 24, 52, "GPS_RAW_INT"},
    {OF_MSG_GLOBAL_POSITION_INT, 104, 28, "GLOBAL_POSITION_INT"},
    {OF_MSG_MISSION_CURRENT, 28, 18, "MISSION_CURRENT"},
    {OF_MSG_BATTERY_STATUS, 154, 54, "BATTERY_STATUS"},
    {OF_MSG_STATUSTEXT, 83, 54, "STATUSTEXT"},
};
#define NTABLE (sizeof TABLE / sizeof TABLE[0])

static int find(uint32_t id) {
    for (size_t i = 0; i < NTABLE; i++) if (TABLE[i].id == id) return (int)i;
    return -1;
}
int of_mav_crc_extra(uint32_t id) { int i = find(id); return i < 0 ? -1 : TABLE[i].extra; }
int of_mav_full_len(uint32_t id) { int i = find(id); return i < 0 ? -1 : TABLE[i].len; }
const char *of_mav_name(uint32_t id) { int i = find(id); return i < 0 ? "UNKNOWN" : TABLE[i].name; }

uint16_t of_x25_crc(const uint8_t *data, size_t n, int extra) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i <= n; i++) {
        uint8_t b;
        if (i < n) b = data[i];
        else if (extra >= 0) b = (uint8_t)extra;
        else break;
        uint8_t tmp = b ^ (uint8_t)(crc & 0xFF);
        tmp ^= (uint8_t)(tmp << 4);
        crc = (uint16_t)((crc >> 8) ^ ((uint16_t)tmp << 8) ^ ((uint16_t)tmp << 3) ^ (tmp >> 4));
    }
    return crc;
}

int of_mav_parse(const uint8_t *d, size_t n, of_mav_frame *f, const char **err) {
    const char *e = NULL;
    size_t hdr, plen;
    memset(f, 0, sizeof *f);
    if (n == 0) { e = "empty frame"; goto fail; }
    if (d[0] == 0xFE) {
        if (n < 8) { e = "frame too short"; goto fail; }
        plen = d[1]; hdr = 6;
        if (n != plen + 8) { e = "length mismatch"; goto fail; }
        f->version = 1; f->seq = d[2]; f->sysid = d[3]; f->compid = d[4]; f->msgid = d[5];
    } else if (d[0] == 0xFD) {
        if (n < 12) { e = "frame too short"; goto fail; }
        plen = d[1]; hdr = 10;
        if (d[2] & 0x01) { e = "signed MAVLink 2 frame rejected"; goto fail; }
        if (d[2] & ~0x01) { e = "unsupported incompat_flags"; goto fail; }
        if (n != plen + 12) { e = "length mismatch"; goto fail; }
        f->version = 2; f->seq = d[4]; f->sysid = d[5]; f->compid = d[6];
        f->msgid = (uint32_t)d[7] | (uint32_t)d[8] << 8 | (uint32_t)d[9] << 16;
    } else { e = "bad magic"; goto fail; }
    int extra = of_mav_crc_extra(f->msgid);
    if (extra < 0) { e = "unsupported msgid"; goto fail; }
    uint16_t want = (uint16_t)(d[n-2] | d[n-1] << 8);
    if (of_x25_crc(d + 1, n - 3, extra) != want) { e = "CRC mismatch"; goto fail; }
    if ((int)plen > of_mav_full_len(f->msgid)) { e = "payload too long"; goto fail; }
    f->payload_len = (uint8_t)plen;
    memcpy(f->payload, d + hdr, plen); /* rest stays zero = MAVLink 2 trailing-zero extension */
    return 0;
fail:
    if (err) *err = e;
    return -1;
}

/* little-endian readers */
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int32_t i32(const uint8_t *p) { return (int32_t)u32(p); }
static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int16_t i16(const uint8_t *p) { return (int16_t)u16(p); }

int of_mav_to_json(const of_mav_frame *f, char *b, size_t cap) {
    const uint8_t *p = f->payload;
    int w = snprintf(b, cap, "{\"msg\":\"%s\",\"v\":%d,\"sysid\":%u,\"compid\":%u,\"seq\":%u",
                     of_mav_name(f->msgid), f->version, f->sysid, f->compid, f->seq);
    if (w < 0 || (size_t)w >= cap) return -1;
    char *o = b + w; size_t left = cap - (size_t)w;
    int k = 0;
    switch (f->msgid) {
    case OF_MSG_HEARTBEAT:
        k = snprintf(o, left, ",\"custom_mode\":%u,\"type\":%u,\"autopilot\":%u,\"base_mode\":%u,\"system_status\":%u,\"armed\":%s}",
                     u32(p), p[4], p[5], p[6], p[7], (p[6] & 0x80) ? "true" : "false");
        break;
    case OF_MSG_GLOBAL_POSITION_INT:
        k = snprintf(o, left, ",\"time_boot_ms\":%u,\"lat\":%d,\"lon\":%d,\"alt\":%d,\"relative_alt\":%d,\"vx\":%d,\"vy\":%d,\"vz\":%d,\"hdg\":%u}",
                     u32(p), i32(p+4), i32(p+8), i32(p+12), i32(p+16), i16(p+20), i16(p+22), i16(p+24), u16(p+26));
        break;
    case OF_MSG_SYS_STATUS:
        k = snprintf(o, left, ",\"load\":%u,\"voltage_battery\":%u,\"current_battery\":%d,\"drop_rate_comm\":%u,\"battery_remaining\":%d}",
                     u16(p+12), u16(p+14), i16(p+16), u16(p+18), (int8_t)p[30]);
        break;
    case OF_MSG_GPS_RAW_INT:
        k = snprintf(o, left, ",\"lat\":%d,\"lon\":%d,\"alt\":%d,\"eph\":%u,\"fix_type\":%u,\"satellites_visible\":%u}",
                     i32(p+8), i32(p+12), i32(p+16), u16(p+20), p[28], p[29]);
        break;
    case OF_MSG_MISSION_CURRENT:
        k = snprintf(o, left, ",\"mission_seq\":%u,\"total\":%u}", u16(p), u16(p+2));
        break;
    case OF_MSG_BATTERY_STATUS:
        k = snprintf(o, left, ",\"current_consumed\":%d,\"temperature\":%d,\"voltage0\":%u,\"current_battery\":%d,\"battery_remaining\":%d,\"fault_bitmask\":%u}",
                     i32(p), i16(p+8), u16(p+10), i16(p+30), (int8_t)p[35], u32(p+50));
        break;
    case OF_MSG_STATUSTEXT: {
        char text[51]; size_t j = 0;
        for (size_t i = 0; i < 50 && p[1+i]; i++) {
            char c = (char)p[1+i];
            if (c == '"' || c == '\\' || (unsigned char)c < 0x20 || (unsigned char)c > 0x7e) c = '?';
            text[j++] = c;
        }
        text[j] = 0;
        k = snprintf(o, left, ",\"severity\":%u,\"text\":\"%s\"}", p[0], text);
        break;
    }
    default:
        k = snprintf(o, left, "}");
    }
    if (k < 0 || (size_t)k >= left) return -1;
    return w + k;
}

size_t of_mav_encode(int version, uint32_t msgid, const uint8_t *payload, size_t plen,
                     uint8_t seq, uint8_t sysid, uint8_t compid, uint8_t *out) {
    int extra = of_mav_crc_extra(msgid);
    size_t n;
    if (version == 2) {
        while (plen > 1 && payload[plen-1] == 0) plen--; /* MAVLink 2 trims trailing zeros */
        out[0] = 0xFD; out[1] = (uint8_t)plen; out[2] = 0; out[3] = 0; out[4] = seq; out[5] = sysid; out[6] = compid;
        out[7] = (uint8_t)msgid; out[8] = (uint8_t)(msgid >> 8); out[9] = (uint8_t)(msgid >> 16);
        memcpy(out + 10, payload, plen);
        n = 10 + plen;
    } else {
        out[0] = 0xFE; out[1] = (uint8_t)plen; out[2] = seq; out[3] = sysid; out[4] = compid; out[5] = (uint8_t)msgid;
        memcpy(out + 6, payload, plen);
        n = 6 + plen;
    }
    uint16_t crc = of_x25_crc(out + 1, n - 1, extra);
    out[n] = (uint8_t)crc; out[n+1] = (uint8_t)(crc >> 8);
    return n + 2;
}
