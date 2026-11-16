#!/usr/bin/env python3
"""Film the ttyd page running session.py: headless Chromium video 1600x900, start time in OUT/rec.json.
Usage: python3 qnx/video/rec.py http://127.0.0.1:PORT OUT_DIR"""
import json, pathlib, sys, time
from playwright.sync_api import sync_playwright
url, out = sys.argv[1], pathlib.Path(sys.argv[2])
with sync_playwright() as p:
    b = p.chromium.launch(headless=True)
    ctx = b.new_context(viewport={"width": 1600, "height": 900}, record_video_dir=str(out / "raw"),
                        record_video_size={"width": 1600, "height": 900})
    t_ctx = time.time()
    pg = ctx.new_page(); t_page = time.time()
    pg.goto(url)
    t0 = time.time()
    while time.time() - t0 < 420:
        txt = pg.evaluate("() => { const t = window.term; if (!t) return ''; const b = t.buffer.active; let s=''; for (let i=0;i<b.length;i++){const l=b.getLine(i); if(l) s+=l.translateToString(true)+'\\n';} return s; }")
        if 'DEMO_DONE_MARKER' in txt: break
        time.sleep(0.5)
    pg.screenshot(path=str(out / "last.png"))
    vid = pg.video.path()
    ctx.close(); b.close()
(out / "rec.json").write_text(json.dumps({"t_ctx": t_ctx, "t_page": t_page, "video": str(vid)}, indent=1))
print("video", vid)
