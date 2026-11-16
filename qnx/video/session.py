#!/usr/bin/env python3
"""Runs inside ttyd while rec.py films the browser. Boots the QNX image, then plays each scene of scenes.json
on the guest over ssh, clears the screen between scenes, holds each scene for its narration length and
logs scene start times (epoch seconds) to OUT/markers.json for build.py.
Usage: python3 qnx/video/session.py OUT_DIR   (VM_DIR, QEMU, SSH_KEY as for qnx/vm/make-vm.sh)"""
import json, pathlib, subprocess, sys, time
HERE = pathlib.Path(__file__).resolve().parent; REPO = HERE.parent.parent
OUT = pathlib.Path(sys.argv[1]); VM = str(REPO / "qnx/vm/make-vm.sh")
scenes = json.loads((HERE / "scenes.json").read_text())
durs = json.loads((OUT / "durations.json").read_text())
marks = []
def w(s): sys.stdout.write(s); sys.stdout.flush()
def mark(i, kind="start"):
    marks.append({"id": scenes[i]["id"] if i < len(scenes) else "end", "kind": kind, "t": time.time()})
    (OUT / "markers.json").write_text(json.dumps(marks, indent=1))
def header(t): w("\033[2J\033[H\033[1;36mOpenField Evidence Node on QNX 8.0\033[0m\n\n\033[1m== %s\033[0m\n\n" % t)
def hold(t0, sid, pad=1.2, after=4.0):
    # keep the scene up for its narration, and at least `after` seconds once the last output is on screen
    left = max(durs[sid] + pad - (time.time() - t0), after)
    if left > 0: time.sleep(left)
subprocess.run([VM, "stop"], capture_output=True); time.sleep(1)
for i, sc in enumerate(scenes):
    if "card" in sc:
        w("\033[2J\033[H"); mark(i); time.sleep(durs[sc["id"]] + 1.0); continue
    header(sc["title"]); t0 = time.time(); mark(i)
    if sc["id"] == "boot":
        con = pathlib.Path(subprocess.run(["bash", "-c", "echo ${VM_DIR:-$HOME/qnx-vm}"], capture_output=True, text=True).stdout.strip()) / "console.log"
        subprocess.Popen([VM, "boot"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(80):
            if con.exists(): break
            time.sleep(0.5)
        subprocess.run(["python3", str(HERE / "follow.py"), str(con), "Startup complete"])
        time.sleep(1.5); mark(i, "ready")
        # wait until sshd answers
        for _ in range(40):
            if subprocess.run([VM, "ssh", "true"], capture_output=True).returncode == 0: break
            time.sleep(2)
        time.sleep(1.0); continue
    for c in sc.get("cmds", []):
        w("\033[32mqnx#\033[0m %s\n" % (c if len(c) < 110 else c[:107] + "..."))
        subprocess.run([VM, "ssh", c]); w("\n")
    if "host" in sc:
        w("\033[33mhost$\033[0m %s\n" % sc["host"]); subprocess.run(sc["host"].split(), cwd=REPO)
        time.sleep(sc.get("after", 0))
    hold(t0, sc["id"])
mark(len(scenes))
subprocess.run([VM, "stop"], capture_output=True)
w("\nDEMO_DONE_MARKER\n"); time.sleep(30)
