#!/usr/bin/env python3
"""Narration for the Devpost video: one edge-tts mp3 per scene, durations in durations.json.
Usage: python3 qnx/video/tts.py OUT_DIR   (EDGE_TTS, VOICE, RATE env override the defaults)"""
import json, os, pathlib, subprocess, sys, time
HERE = pathlib.Path(__file__).resolve().parent
OUT = pathlib.Path(sys.argv[1]); (OUT / "tts").mkdir(parents=True, exist_ok=True)
EDGE = os.environ.get("EDGE_TTS", "/data/venvs/edge-tts/bin/edge-tts")
VOICE = os.environ.get("VOICE", "en-US-AndrewNeural"); RATE = os.environ.get("RATE", "+4%")
def dur(p):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", str(p)],
                       capture_output=True, text=True, check=True)
    return float(r.stdout.strip())
out = {}
for sc in json.loads((HERE / "scenes.json").read_text()):
    mp3 = OUT / "tts" / f"{sc['id']}.mp3"
    for attempt in range(4):
        r = subprocess.run([EDGE, "--voice", VOICE, f"--rate={RATE}", "--text", sc["narrator"], "--write-media", str(mp3)],
                           capture_output=True, text=True)
        if r.returncode == 0 and mp3.exists() and mp3.stat().st_size > 0:
            break
        time.sleep(2 + attempt)
    else:
        sys.exit(f"tts failed for {sc['id']}: {r.stderr[-300:]}")
    out[sc["id"]] = round(dur(mp3), 3)
(OUT / "durations.json").write_text(json.dumps(out, indent=1))
print(json.dumps(out), "total", round(sum(out.values()), 1))
