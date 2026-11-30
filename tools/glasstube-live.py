#!/usr/bin/python3
"""GlassTube against the real site (CI): search, a channel feed, a video's streams, SponsorBlock,
dislikes and a download. Prints PASS/FAIL per check; YouTube may block cloud machines, so CI only reports."""
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "files/system/usr/share/gill-osaab/glasstube"))
import tube_core as t  # noqa: E402

tmp = Path(tempfile.mkdtemp())
store = t.Store(tmp / "data", tmp / "conf")
store.set_setting("download_dir", str(tmp / "Videos" / "GlassTube"))
tube = t.Tube(store)
print("fetched newest yt-dlp:", tube.yt.update(0))
print("yt-dlp", tube.yt.version())
VID = "jNQXAC9IVRw"  # "Me at the zoo", 19 seconds
fails = 0


def check(name, fn):
    global fails
    t0 = time.time()
    try:
        out = fn()
        print(f"PASS {name} ({time.time() - t0:.1f}s): {out}")
    except Exception as e:
        fails += 1
        print(f"FAIL {name}: {str(e).splitlines()[0][:300]}")


check("search", lambda: [v["title"][:40] for v in tube.search("nasa", 5)])
check("channel feed", lambda: len(tube.channel_feed("UCLA_DiR1FfKNvjuUpBHmylQ")))
check("video", lambda: (lambda v: (v["title"], v["qualities"][:4], v["stream"]["height"], bool(v["stream"]["audio"])))(tube.video(VID)))
check("related", lambda: len(tube.related({"id": VID, "title": "Me at the zoo"})))
check("sponsorblock", lambda: tube.sponsor_segments("dQw4w9WgXcQ"))
check("dislikes", lambda: tube.dislikes(VID))


def dl():
    res = {}
    tube.download(VID, "Me at the zoo", "mp4", 360, lambda *a: None, lambda ok, msg: res.update(ok=ok, msg=msg))
    if not res.get("ok"):
        raise RuntimeError(res.get("msg"))
    p = Path(res["msg"])
    return f"{p.name} {p.stat().st_size} bytes"


check("download", dl)
print("LIVE", "all good" if not fails else f"{fails} failed")
