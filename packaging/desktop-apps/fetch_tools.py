"""Downloads what the packaged GlassTube carries next to it, into <folder>:
  libmpv-2.dll (Windows: the video player), and in tools/: deno (YouTube's player needs a JavaScript
  runtime) and ffmpeg/ffprobe (joins video and sound for downloads).
Usage: python fetch_tools.py windows|linux <folder>"""
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import zipfile
from pathlib import Path

target, out = sys.argv[1], Path(sys.argv[2])
tools = out / "tools"
tools.mkdir(parents=True, exist_ok=True)


def get(url, api=False):
    headers = {"User-Agent": "gill-osaab-ci"}
    if api and os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    for attempt in range(3):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=300) as r:
                return r.read()
        except OSError as e:
            err = e
    raise SystemExit(f"download failed: {url}: {err}")


exe = ".exe" if target == "windows" else ""

# deno
deno = "deno-x86_64-pc-windows-msvc.zip" if target == "windows" else "deno-x86_64-unknown-linux-gnu.zip"
with zipfile.ZipFile(io.BytesIO(get(f"https://github.com/denoland/deno/releases/latest/download/{deno}"))) as z:
    (tools / f"deno{exe}").write_bytes(z.read(f"deno{exe}"))

# ffmpeg + ffprobe (yt-dlp's own builds)
if target == "windows":
    data = get("https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl.zip")
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for n in z.namelist():
            if re.search(r"/bin/(ffmpeg|ffprobe)\.exe$", n):
                (tools / Path(n).name).write_bytes(z.read(n))
else:
    data = get("https://github.com/yt-dlp/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-linux64-gpl.tar.xz")
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:xz") as t:
        for m in t.getmembers():
            if re.search(r"/bin/(ffmpeg|ffprobe)$", m.name):
                (tools / Path(m.name).name).write_bytes(t.extractfile(m).read())

# libmpv (Windows; on Linux it comes from the system: mpv-libs / libmpv2)
if target == "windows":
    rel = json.loads(get("https://api.github.com/repos/shinchiro/mpv-winbuild-cmake/releases/latest", api=True))
    asset = next(a for a in rel["assets"] if re.fullmatch(r"mpv-dev-x86_64-\d{8}-git-[0-9a-f]+\.7z", a["name"]))
    with tempfile.TemporaryDirectory() as tmp:
        arc = Path(tmp) / asset["name"]
        arc.write_bytes(get(asset["browser_download_url"]))
        subprocess.run(["7z", "e", "-y", f"-o{tmp}", str(arc), "libmpv-2.dll"], check=True, stdout=subprocess.DEVNULL)
        shutil.copy(Path(tmp) / "libmpv-2.dll", out / "libmpv-2.dll")
    print("libmpv:", asset["name"])

for f in sorted(p for p in out.rglob("*") if p.is_file()):
    f.chmod(0o755)
    print(f"{f.relative_to(out)}: {f.stat().st_size // 1_000_000} MB")
