/* Minimal MAVLink v1/v2 frame decoder for the telemetry subset OpenField journals.
 * C port of backend/mavlink_wire.py from OpenField Autonomy (same CRC_EXTRA table, same field layout). */
#ifndef OF_MAVLINK_MIN_H
#define OF_MAVLINK_MIN_H
#include <stddef.h>
#include <stdint.h>

enum { OF_MSG_HEARTBEAT = 0, OF_MSG_SYS_STATUS = 1, OF_MSG_GPS_RAW_INT = 24,
       OF_MSG_GLOBAL_POSITION_INT = 33, OF_MSG_MISSION_CURRENT = 42,
       OF_MSG_BATTERY_STATUS = 147, OF_MSG_STATUSTEXT = 253 };

typedef struct {
    int version;            /* 1 or 2 */
    uint8_t seq, sysid, compid;
    uint32_t msgid;
    uint8_t payload_len;
    uint8_t payload[255];   /* zero-extended to the full message length */
} of_mav_frame;

uint16_t of_x25_crc(const uint8_t *data, size_t n, int extra /* -1 = none */);
int of_mav_crc_extra(uint32_t msgid);           /* -1 if unsupported */
int of_mav_full_len(uint32_t msgid);            /* full MAVLink 2 payload length */
const char *of_mav_name(uint32_t msgid);

/* Returns 0 on success, negative error code otherwise; err gets a short reason. */
int of_mav_parse(const uint8_t *dgram, size_t n, of_mav_frame *out, const char **err);

/* Render the decoded fields as a compact JSON object (no spaces, fixed key order). Returns bytes written. */
int of_mav_to_json(const of_mav_frame *f, char *buf, size_t cap);

/* Encoders used by the self-test and the host-side simulator. Return frame length. */
size_t of_mav_encode(int version, uint32_t msgid, const uint8_t *payload, size_t plen,
                     uint8_t seq, uint8_t sysid, uint8_t compid, uint8_t *out);

#endif
