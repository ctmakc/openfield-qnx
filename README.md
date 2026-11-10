# OpenField Telemetry Evidence Node for QNX 8.0

`ofnode` is the field-side half of OpenField Autonomy: a small real-time process that sits on the
robot or drone companion computer, listens to the autopilot's MAVLink telemetry (ArduPilot / PX4),
and writes every frame into an append-only journal that nobody can quietly edit afterwards.
Each entry is chained to the previous one with SHA-256 and signed with a per-device HMAC key, so a
dealer, an agronomist or an insurer can later prove what the machine reported and when.

QNX Global Hackathon 2026 category: **Robotics & Medical**.

## What runs on QNX

| Piece | QNX 8.0 facility used | File |
|---|---|---|
| Receive path at fixed real-time priority | `pthread_setschedparam(SCHED_FIFO)` | `src/ofnode.c` `set_rt_priority()` |
| Link watchdog (LINK_LOST / LINK_RESTORED events) | kernel timer delivering pulses: `ChannelCreate`, `ConnectAttach`, `SIGEV_PULSE_INIT`, `timer_create`, `MsgReceivePulse` | `src/ofnode.c` `watchdog_main()` |
| Receive-to-journal latency per frame | `ClockCycles()` + `SYSPAGE_ENTRY(qtime)->cycles_per_sec` | `src/ofnode.c` `cycles_now()` |
| MAVLink v1/v2 decoder (CRC-X25 with CRC_EXTRA, v2 zero-trim) | portable C11 | `src/mavlink_min.c` |
| Hash-chained, HMAC-signed journal with resume after power loss | `fsync` every N entries | `src/journal.c` |

On a non-QNX POSIX host the same sources build with portable fallbacks (nanosleep watchdog,
`clock_gettime` latency) so the logic is unit-tested on the development machine before it goes to the target.

## Build

Host (Linux), for tests:

```sh
make test          # builds build/host/{ofnode,selftest} and runs the self-test
```

QNX 8.0 (QNX Everywhere, SDP 8.0 installed with QNX Software Center):

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx                  # x86_64 target -> build/x86_64/ofnode, build/x86_64/selftest
make qnx ARCH=aarch64le   # Raspberry Pi 4/5 or QEMU aarch64
```

Toolchain: `qcc -Vgcc_ntox86_64` / `-Vgcc_ntoaarch64le`, linked with `libsocket`.

## Run on QEMU

See [`qnx/QEMU.md`](qnx/QEMU.md) for the SDP install, the image build and the recorded run.
In short: `make qnx`, then `qnx/vm/make-vm.sh build && qnx/vm/make-vm.sh boot` puts `ofnode`,
`selftest` and a 32-byte `device.key` into `/data` of an x86_64 QNX 8.0 QEMU image, and
`qnx/vm/demo.sh` runs the whole sequence below. By hand:

```sh
# on the QNX target
./selftest
./ofnode -p 14550 -j /data/journal.jsonl -k /data/device.key -r 30 -d 3000
# on the host
python3 tools/mavsim.py 127.0.0.1 14550 --seconds 20 --gap 5 --v2   # make-vm.sh forwards 14550/udp
# back on the target
./ofnode -V /data/journal.jsonl -k /data/device.key
```

`tools/mavsim.py` streams a short field mission (HEARTBEAT, SYS_STATUS, BATTERY_STATUS,
GLOBAL_POSITION_INT, a STATUSTEXT, one deliberately corrupted frame) and pauses HEARTBEAT in the
middle so the watchdog writes `LINK_LOST`, then `LINK_UP` when the stream returns.

## Journal format

One JSON object per line:

```json
{"seq":31,"t_mono_ns":...,"rx_lat_ns":...,"src":"10.0.2.2:47801","frame":{"msg":"GLOBAL_POSITION_INT",...},
 "prev":"<sha256 of previous entry>","hash":"<sha256(prev || body)>","sig":"<hmac-sha256(device_key, hash)>"}
```

`ofnode -V` re-computes the chain and every signature and points at the first edited, reordered
or foreign-key line. The format is the one the OpenField server already imports for evidence packs.

## Status

* Done (03.11.2026): decoder, journal, watchdog, simulator, self-test; host end-to-end run:
  65 frames, 1 corrupted frame rejected, LINK_LOST/LINK_UP written, `OK 71 entries verified`.
* Next: build with QNX SDP 8.0 `qcc`, run under QEMU x86_64, measure latency with `ClockCycles()`
  under load, record the demo video.

## Built during the hackathon

This repository was created on 3 November 2026 for the QNX Global Hackathon. The decoder is a C
port of the Python MAVLink reader from OpenField Autonomy (same message subset and CRC table);
everything QNX-specific is new.

## License

Apache License 2.0, see `LICENSE`.
