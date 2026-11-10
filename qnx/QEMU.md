# Running ofnode on QNX 8.0 under QEMU (x86_64)

Recorded 10.11.2026 on a Linux host without KVM and without root: QNX SDP 8.0
(`com.qnx.qnx800/8.0.0.00141T202311271501L` with autopatch, qcc 12.2.0), QNX Software Center 2.0.4,
QEMU 8.2.2 in TCG mode, user-mode networking. Logs of that run are in
[`runs/2026-11-10-qemu-x86_64/`](runs/2026-11-10-qemu-x86_64/).

## 1. Install SDP 8.0 headless

```sh
./qnx-setup-2.0.4-202501021438-linux.run --nox11 -- force-override disable-auto-start agree-to-license-terms ~/qnx
cd ~/qnx/qnxsoftwarecenter
./qnxsoftwarecenter_clt -myqnx.user <myQNX e-mail> -myqnx.password <password> -addLicenseKey <license key from License Manager>
./qnxsoftwarecenter_clt -myqnx.user <myQNX e-mail> -myqnx.password <password> \
    -mirror -installBaseline com.qnx.qnx800 -destination ~/qnx800
```

Notes from the run:
- `-syncLicenseKeys` returned nothing for a freshly deployed non-commercial seat; `-addLicenseKey`
  with the key shown in License Manager activated it.
- `-mirrorBaseline com.qnx.qnx800` alone fails with
  `requires 'package; com.qnx.qnx800.target' but it could not be found`; a full `-mirror` works
  (install took about 3 minutes, 3.5 GB).

## 2. Build

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx                 # build/x86_64/{ofnode,selftest}
make qnx ARCH=aarch64le  # build/aarch64le/{ofnode,selftest}
```

Both targets build without warnings.

## 3. Image and boot

```sh
qnx/vm/make-vm.sh build   # mkqnximage --type=qemu --arch=x86_64, binaries and device.key go into /data
qnx/vm/make-vm.sh boot    # QEMU in the background; ssh on 127.0.0.1:2222, MAVLink on 127.0.0.1:14550/udp
```

`make-vm.sh` works around two problems of the stock `mkqnximage` image on this SDP level, through
`local/snippets` only (no SDP files are touched):
- the SDP ships OpenSSH 10.4, which needs `sshd-auth`; the stock image contains only `sshd-session`,
  so its sshd cannot start. The script adds `sshd-auth` and an sshd config with `SshdAuthPath`;
- under TCG with `-cpu max`, OpenSSL's CPU feature probe makes sshd fault (`Memory fault` in the
  boot log). The script starts sshd with `OPENSSL_ia32cap='~0x200000000000000:0'`. With `-cpu Nehalem`
  the kernel does not boot at all. With KVM the script uses `-cpu host`.

Boot to `Startup complete` takes about 40 s in TCG.

## 4. Run

```sh
qnx/vm/demo.sh
```

Result of the recorded run ([`demo.log`](runs/2026-11-10-qemu-x86_64/demo.log)):

| Check | Result |
|---|---|
| `selftest` on QNX | 11/11 ok |
| receive thread | SCHED_FIFO priority 30 |
| frames from `mavsim.py` (20 s, MAVLink v2) | 160 accepted, 1 rejected (CRC mismatch, the deliberately corrupted frame) |
| pulse watchdog, deadline 3000 ms | LINK_LOST after 3142 ms of silence, LINK_UP when heartbeats returned |
| `ofnode -V` on the journal | `OK 166 entries verified (hash chain + HMAC)`, exit 0 |
| `ofnode -V` after editing line 40 | `FAIL line 40: content hash mismatch (edited entry)`, exit 1 |
| receive-to-journal latency, `ClockCycles()` | p50 178 µs, p95 1.16 ms, max 84 ms |

The latency numbers come from full software emulation (TCG, no KVM) and are an upper bound;
re-measure on KVM or on a Raspberry Pi before quoting them in the submission text.
