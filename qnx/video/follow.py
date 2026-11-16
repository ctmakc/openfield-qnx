#!/usr/bin/env python3
"""Tail a QEMU serial log to the terminal until a marker string appears (150 s cap)."""
import re, sys, time
p, stop = sys.argv[1], sys.argv[2]
end = time.time() + 150; pos = 0; buf = ''
while time.time() < end:
    try:
        with open(p, 'rb') as f:
            f.seek(pos); d = f.read(); pos += len(d)
    except FileNotFoundError:
        d = b''
    if d:
        t = re.sub(r'\x1b\[[0-9;?]*[A-Za-z]', '', d.decode(errors='replace')).replace('\r', '')
        sys.stdout.write(t); sys.stdout.flush(); buf += t
        if stop in buf: break
    time.sleep(0.2)
