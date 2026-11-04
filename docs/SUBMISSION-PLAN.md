# QNX Global Hackathon 2026: plan to submission

Deadline: 15 Dec 2026, 14:00 ET (11:00 PST) on Devpost, category **Robotics & Medical**, solo (Maksym Stepanenko, ctmakc).
GrantOps card: eb003160. Status on 04.11: registered on Devpost, myQNX account active, code builds and passes on Linux.

## Where it stands (04.11)

| Step | State |
|---|---|
| Devpost registration | done 03.11 (welcome email 1a1a48da882a91d5) |
| myQNX account | active 03.11 |
| SDP 8.0 non-commercial licence | requested 03.11 22:21 ET, serial 911285-10379158; on 04.11 15:40 ET the License Manager still lists no products and the Software Center download asks for a deployed licence. Follow-up to QNX Licensing drafted (mail spool #acff6c14). |
| Host build and self-test | 11/11 ok, 65-frame run verified (docs in README) |
| Devpost project draft | blocked: "Create project" and "Start project" sit behind Google reCAPTCHA. Owner clicks once at https://devpost.com/submit-to/31083-qnx-global-hackathon/manage/submissions |

## Steps once the licence appears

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
