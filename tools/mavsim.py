#!/usr/bin/env python3
"""Host-side MAVLink telemetry simulator for ofnode (no third-party deps).

Streams a short field-robot mission over UDP: HEARTBEAT 1 Hz, GLOBAL_POSITION_INT 5 Hz,
SYS_STATUS/BATTERY_STATUS 1 Hz, a STATUSTEXT, then pauses HEARTBEAT to exercise the
link watchdog, then resumes. Also sends one corrupted frame to show CRC rejection.

usage: mavsim.py HOST PORT [--seconds 12] [--gap 4] [--v2]
"""
import argparse, socket, struct, time

CRC_EXTRA = {0: 50, 1: 124, 33: 104, 147: 154, 253: 83}

def x25(data, extra):
    crc = 0xFFFF
    for b in list(data) + [extra]:
        tmp = b ^ (crc & 0xFF)
        tmp ^= (tmp << 4) & 0xFF
        crc = ((crc >> 8) ^ (tmp << 8) ^ (tmp << 3) ^ (tmp >> 4)) & 0xFFFF
    return crc

def frame(msgid, payload, seq, v2=False, sysid=1, compid=1):
    if v2:
        payload = payload.rstrip(b"\x00") or b"\x00"
        hdr = bytes([len(payload), 0, 0, seq & 255, sysid, compid, msgid & 255, (msgid >> 8) & 255, (msgid >> 16) & 255])
        body = hdr + payload
        return b"\xfd" + body + struct.pack("<H", x25(body, CRC_EXTRA[msgid]))
    hdr = bytes([len(payload), seq & 255, sysid, compid, msgid])
    body = hdr + payload
    return b"\xfe" + body + struct.pack("<H", x25(body, CRC_EXTRA[msgid]))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("host"); ap.add_argument("port", type=int)
    ap.add_argument("--seconds", type=float, default=12); ap.add_argument("--gap", type=float, default=4)
    ap.add_argument("--v2", action="store_true")
    a = ap.parse_args()
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    dst = (a.host, a.port)
    seq = 0
    lat0, lon0 = 451234560, -755432100  # Ottawa-area test field, 1e-7 deg
    t0 = time.monotonic(); tick = 0
    gap_start = a.seconds * 0.4
    sent_text = sent_bad = False
    while time.monotonic() - t0 < a.seconds + a.gap:
        el = time.monotonic() - t0
        in_gap = gap_start <= el < gap_start + a.gap
        if tick % 5 == 0 and not in_gap:
            armed = 0x80 if el > 1 else 0
            s.sendto(frame(0, struct.pack("<IBBBBB", 0, 10, 3, 0x51 | armed, 4, 3), seq, a.v2), dst); seq += 1
            s.sendto(frame(1, struct.pack("<IIIHHhHHHHHHbIII", 0, 0, 0, 250, 12400 - int(el * 10), 830, 0, 0, 0, 0, 0, 0, max(0, 92 - int(el)), 0, 0, 0), seq, a.v2), dst); seq += 1
            s.sendto(frame(147, struct.pack("<iih10HhBBBbiB4HBI", int(el * 40), -1, 2150, 12400, *([65535] * 9), 830, 0, 1, 1, max(0, 92 - int(el)), 0, 1, 0, 0, 0, 0, 0, 0), seq, a.v2), dst); seq += 1
        if not in_gap:
            row = tick * 3
            s.sendto(frame(33, struct.pack("<IiiiihhhH", int(el * 1000), lat0 + row, lon0 + (tick % 40) * 2, 95000, 1200, 120, 0, 0, 9000), seq, a.v2), dst); seq += 1
        if el > 2 and not sent_text:
            s.sendto(frame(253, struct.pack("<B50sHB", 4, b"Row 12 obstacle: tractor pause", 0, 0), seq, a.v2), dst); seq += 1
            sent_text = True
        if el > 3 and not sent_bad:
            bad = bytearray(frame(33, struct.pack("<IiiiihhhH", 1, 2, 3, 4, 5, 6, 7, 8, 9), seq, a.v2)); bad[-1] ^= 0xFF
            s.sendto(bytes(bad), dst); sent_bad = True
        tick += 1
        time.sleep(0.2)
    print(f"sent {seq} frames to {a.host}:{a.port}")

if __name__ == "__main__":
    main()
