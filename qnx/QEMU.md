# Running ofnode on QNX 8.0 under QEMU (x86_64)

1. Install QNX Software Center (myQNX, QNX Everywhere license) and SDP 8.0 into `~/qnx800`.
2. `source ~/qnx800/qnxsdp-env.sh`
3. Build a QEMU image with the SDP tool:
   ```sh
   mkdir -p ~/qnx-vm && cd ~/qnx-vm
   mkqnximage --type=qemu --arch=x86_64 --clean --run --ssh-ident=none
   ```
   `mkqnximage` prints the target IP (user-mode bridge, usually 172.31.1.x).
4. Copy binaries: `scp build/x86_64/ofnode build/x86_64/selftest device.key root@<ip>:/data/`
5. Run the commands from README "Run on QEMU".

Status 03.11.2026: SDP license requested, image not built yet. This file is updated with the
exact commands and output once the run is recorded.
