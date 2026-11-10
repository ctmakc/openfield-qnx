# QNX Global Hackathon 2026: plan to submission

Deadline: 15 Dec 2026, 14:00 ET (11:00 PST) on Devpost, category **Robotics & Medical**, solo (Maksym Stepanenko, ctmakc).
GrantOps card: eb003160. Status on 10.11: licence deployed, SDP 8.0 installed, ofnode built with qcc and run on QNX 8.0 under QEMU.

## Where it stands (10.11)

| Step | State |
|---|---|
| Devpost registration | done 03.11 (welcome email 1a1a48da882a91d5) |
| myQNX account | active 03.11 |
| SDP 8.0 non-commercial licence | serial 911285-10379158 appeared in License Manager on 10.11 after a ticket to myQNX support (Martin Domingo, reply sent 10.11). Accepted and deployed to ctmakc@gmail.com the same day; status Deployed; QNX Software Center shows the key Activated |
| SDP 8.0 install | done 10.11, `~/qnx800` (com.qnx.qnx800 8.0.0.00141T202311271501L + autopatch, qcc 12.2.0) |
| QNX build | done 10.11: x86_64 and aarch64le, no warnings (fix: `_QNX_SOURCE` next to `_POSIX_C_SOURCE`) |
| QEMU run (steps 4-5) | done 10.11, see `qnx/QEMU.md` and `qnx/runs/2026-11-10-qemu-x86_64/demo.log`: selftest 11/11, 160 frames, 1 CRC reject, LINK_LOST/LINK_UP, verify OK, tampered line 40 fails |
| Host build and self-test | 11/11 ok |
| Video (step 6) | next: record `qnx/vm/demo.sh` in a terminal (asciinema or screen capture), under 3 minutes |
| Devpost project draft | blocked: "Create project" and "Start project" sit behind Google reCAPTCHA. Owner clicks once at https://devpost.com/submit-to/31083-qnx-global-hackathon/manage/submissions ; text below is ready to paste |

## Steps (1-5 done 10.11)

1. License Manager https://www.qnx.com/account/dashboard/ → tick SDP 8.0 → Accept Licenses for Selected Products → Users → Deploy → ctmakc@gmail.com → Save.
2. Download `qnx-setup-2.0.4-202501021438-linux.run` (programid 79441), install QNX Software Center to `~/qnx/qnxsoftwarecenter`, then headless:
   `qnxsoftwarecenter_clt -syncLicenseKeys -myqnx.user ctmakc@gmail.com -myqnx.password "$QNX_MYQNX_PASSWORD" -installBaseline com.qnx.qnx800 -destination ~/qnx800`
   (password lives only in `~/.config/agent-secrets/hackathon-portals.env`).
3. `source ~/qnx800/qnxsdp-env.sh && make qnx` → `build/x86_64/{ofnode,selftest}`.
4. `mkqnximage --type=qemu --arch=x86_64 --build` in a work dir, boot under QEMU with user networking and port 14550/udp forwarded; copy binaries and a 32-byte `device.key`.
5. On target: `./selftest`, `./ofnode -p 14550 -j /data/journal.jsonl -k /data/device.key -r 30 -d 3000`; on host: `python3 tools/mavsim.py 127.0.0.1 14550 --seconds 20 --gap 5 --v2`; then `./ofnode -V ...`. Save the console log and the ClockCycles latency numbers into `qnx/QEMU.md`.
6. Record a video under 3 minutes: QEMU boot, the run, LINK_LOST/LINK_UP, the verify step, one tampered entry failing verification.
7. Make `ctmakc/openfield-qnx` public, fill the Devpost project from the text below, attach the video, Submit, wait for the confirmation email.

Target dates: steps 1–5 within two days of the licence arriving; video and Devpost text by 01.12; submit by 10.12.

## Devpost project text (draft)

**Name:** OpenField Evidence Node for QNX

**Tagline:** A real-time QNX process that turns a robot's MAVLink telemetry into a signed, tamper-evident field record.

**Inspiration.** Field robots and spraying drones report what they did through MAVLink, and those logs end up in disputes with dealers, agronomists and insurers. A plain log file can be edited later. We wanted the record to be trustworthy from the moment the frame arrives on the companion computer.

**What it does.** `ofnode` listens to ArduPilot or PX4 telemetry over UDP, decodes MAVLink v1 and v2 with full CRC checks, rejects corrupted frames, and appends every accepted frame to a journal where each entry carries the SHA-256 of the previous one and an HMAC signature with a per-device key. A watchdog writes LINK_LOST and LINK_UP events when the heartbeat stops and returns. A verify mode replays the chain and points at the first entry that does not match.

**How we built it on QNX.** Receive thread at SCHED_FIFO priority; the watchdog is a kernel timer that delivers pulses to a channel (`ChannelCreate`, `timer_create`, `MsgReceivePulse`); per-frame receive-to-journal latency is measured with `ClockCycles()`; built with `qcc` for x86_64 and aarch64le and run under QEMU.

**Challenges.** Keeping the decoder small and exact (CRC_EXTRA per message, v2 zero-trimmed payloads), and making the journal resume cleanly after a power cut without breaking the chain.

**What's next.** Run it on a Raspberry Pi companion computer next to a real autopilot, and anchor the journal head hash in the OpenField back office so a whole season of field work can be checked in one step.

**Built with:** QNX SDP 8.0, C11, qcc, QEMU, MAVLink, SHA-256, HMAC, Python (simulator).
