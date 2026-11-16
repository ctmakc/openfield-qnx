#!/usr/bin/env python3
"""Cut the raw ttyd recording into scenes, speed up the QEMU boot, add title/outro cards, lay each narration
at its scene start, burn subtitles and write the final mp4 + SRT.
Usage: python3 qnx/video/build.py OUT_DIR FINAL.mp4"""
import json, pathlib, re, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
OUT = pathlib.Path(sys.argv[1]); FINAL = pathlib.Path(sys.argv[2]); SEG = OUT / "seg"; SEG.mkdir(exist_ok=True)
scenes = json.loads((HERE / "scenes.json").read_text())
durs = json.loads((OUT / "durations.json").read_text())
marks = json.loads((OUT / "markers.json").read_text()); rec = json.loads((OUT / "rec.json").read_text())
t0 = rec["t_page"]; raw = rec["video"]
starts = {m["id"]: m["t"] - t0 for m in marks if m["kind"] == "start"}
order = [s["id"] for s in scenes] + ["end"]
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"; FONTB = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
V = "scale=1920:1080:flags=lanczos,fps=30,format=yuv420p"
def run(a): subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *a], check=True)
def card(lines, out):
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("RGB", (1920, 1080), (13, 17, 23)); dr = ImageDraw.Draw(im)
    spec = [(FONTB, 84, (255, 255, 255), 360), (FONT, 46, (88, 196, 220), 490), (FONT, 36, (201, 209, 217), 600)]
    for (f, size, col, y), s in zip(spec, lines):
        ft = ImageFont.truetype(f, size); w = dr.textlength(s, font=ft); dr.text(((1920 - w) / 2, y), s, font=ft, fill=col)
    im.save(out)
timeline, t = [], 0.0
for i, sc in enumerate(scenes):
    sid = sc["id"]; d = durs[sid]; seg = SEG / f"{i:02d}-{sid}.mp4"; mp3 = OUT / "tts" / f"{sid}.mp3"
    a0, a1 = starts[sid], starts[order[i + 1]]
    if "card" in sc:
        L = round(d + 1.4, 2); png = SEG / f"{sid}.png"; card(sc["card"], png)
        run(["-loop", "1", "-framerate", "30", "-t", str(L), "-i", str(png), "-i", str(mp3), "-filter_complex",
             f"[0:v]fade=t=in:st=0:d=0.4,fade=t=out:st={L-0.4}:d=0.4,format=yuv420p[v];[1:a]adelay=300|300,apad[a]",
             "-map", "[v]", "-map", "[a]", "-t", str(L), "-c:v", "libx264", "-crf", "20", "-preset", "medium",
             "-c:a", "aac", "-b:a", "160k", "-ar", "48000", str(seg)])
        tag = None
    else:
        src = a1 - a0
        sp = sc.get("speedup")
        if sp is True: L = round(max(d + 1.0, 8.0), 2)          # boot: squeeze to the narration
        elif sp: L = round(max(d + 1.5, src / sp), 2)           # live run: at most sp times faster
        else: L = round(src, 2)
        k = L / src
        tag = f"fast-forward x{1 / k:.1f}" if k < 0.95 else None
        run(["-ss", f"{a0:.3f}", "-t", f"{src:.3f}", "-i", raw, "-i", str(mp3), "-filter_complex",
             f"[0:v]setpts={k:.5f}*(PTS-STARTPTS),{V}[v];[1:a]adelay=250|250,apad[a]", "-map", "[v]", "-map", "[a]",
             "-t", str(L), "-c:v", "libx264", "-crf", "20", "-preset", "medium", "-c:a", "aac", "-b:a", "160k", "-ar", "48000", str(seg)])
    timeline.append({"id": sid, "t": t, "len": L, "voice": d, "text": sc["narrator"], "seg": str(seg), "tag": tag})
    t += L
(SEG / "list.txt").write_text("".join(f"file '{x['seg']}'\n" for x in timeline))
run(["-f", "concat", "-safe", "0", "-i", str(SEG / "list.txt"), "-c", "copy", str(OUT / "joined.mp4")])
# subtitles: split each narration into sentences, time them by character share of the voice length
def ts(x, sep): h, r = divmod(x, 3600); m, s = divmod(r, 60); return f"{int(h)}:{int(m):02d}:{s:05.2f}" if sep == "." else f"{int(h):02d}:{int(m):02d}:{int(s):02d},{int(round((s % 1) * 1000)) % 1000:03d}"
ass = ["[Script Info]", "ScriptType: v4.00+", "PlayResX: 1920", "PlayResY: 1080", "WrapStyle: 0", "", "[V4+ Styles]",
       "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding",
       "Style: N,DejaVu Sans,40,&H00FFFFFF,&H00FFFFFF,&H00000000,&HB0000000,0,0,0,0,100,100,0,0,3,14,0,2,160,160,48,1",
       "Style: T,DejaVu Sans,34,&H0029B4F0,&H0029B4F0,&H00000000,&H20171110,1,0,0,0,100,100,0,0,3,10,0,9,40,40,30,1",
       "", "[Events]", "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text"]
srt, n = [], 0
for x in timeline:
    if x["tag"]: ass.append(f"Dialogue: 1,{ts(x['t'], '.')},{ts(x['t'] + x['len'], '.')},T,,0,0,0,,{x['tag']}")
    parts = [p.strip() for p in re.split(r"(?<=[.!?])\s+", x["text"]) if p.strip()]
    total = sum(len(p) for p in parts); c = x["t"] + 0.25
    for p in parts:
        d = x["voice"] * len(p) / total; n += 1
        ass.append(f"Dialogue: 0,{ts(c, '.')},{ts(c + d, '.')},N,,0,0,0,,{p}")
        srt += [str(n), f"{ts(c, ',')} --> {ts(c + d, ',')}", p, ""]
        c += d
(OUT / "subs.ass").write_text("\n".join(ass) + "\n"); FINAL.with_suffix(".srt").write_text("\n".join(srt))
run(["-i", str(OUT / "joined.mp4"), "-vf", f"ass={OUT / 'subs.ass'}", "-c:v", "libx264", "-crf", "20", "-preset", "medium",
     "-c:a", "copy", "-movflags", "+faststart", str(FINAL)])
(OUT / "timeline.json").write_text(json.dumps(timeline, indent=1))
print("final", FINAL, "length", round(t, 1))
