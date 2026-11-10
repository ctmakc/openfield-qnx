#!/bin/bash
# End-to-end demo on the QNX guest booted by make-vm.sh: run ofnode, stream a mission from the host,
# verify the journal, then show that one edited entry fails verification. Used for the Devpost video.
set -uo pipefail
REPO=$(cd "$(dirname "$0")/../.." && pwd)
VM="$REPO/qnx/vm/make-vm.sh"

step() { printf '\n\033[1m== %s\033[0m\n' "$*"; }

step "QNX target"
"$VM" ssh 'uname -a'

step "self-test on QNX"
"$VM" ssh 'cd /data && ./selftest'

step "start ofnode (SCHED_FIFO 30, heartbeat deadline 3000 ms)"
"$VM" ssh 'cd /data && rm -f journal.jsonl tampered.jsonl ofnode.log;
  nohup ./ofnode -p 14550 -j /data/journal.jsonl -k /data/device.key -r 30 -d 3000 > /data/ofnode.log 2>&1 &
  echo "ofnode pid $!"'
sleep 2

step "host: stream a 20 s field mission over MAVLink v2, heartbeat pause in the middle"
python3 "$REPO/tools/mavsim.py" 127.0.0.1 14550 --seconds 20 --gap 5 --v2
sleep 5

step "stop ofnode, show its log"
"$VM" ssh 'slay -s SIGINT ofnode; sleep 2; cat /data/ofnode.log; echo; wc -l /data/journal.jsonl'

step "watchdog events in the journal"
"$VM" ssh "grep -E 'LINK_(LOST|UP)' /data/journal.jsonl | cut -c1-150"

step "verify the journal (hash chain + HMAC)"
"$VM" ssh 'cd /data && ./ofnode -V /data/journal.jsonl -k /data/device.key; echo "exit $?"'

step "edit one entry (line 40) and verify again"
"$VM" ssh 'cd /data && sed -e "40s/\"seq\":39,/\"seq\":39,\"x\":1,/" journal.jsonl > tampered.jsonl &&
  ./ofnode -V /data/tampered.jsonl -k /data/device.key; echo "exit $?"'

step "receive-to-journal latency, ClockCycles() (telemetry frames only)"
"$VM" ssh "grep -v '\"src\":\"ofnode\"' /data/journal.jsonl | grep -o '\"rx_lat_ns\":[0-9]*' | cut -d: -f2 | sort -n |
  awk '{a[NR]=\$1} END{printf \"n=%d p50=%d ns p95=%d ns max=%d ns\n\", NR, a[int(NR*0.5)], a[int(NR*0.95)], a[NR]}'"
