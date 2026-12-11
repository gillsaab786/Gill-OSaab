"""GlassTube's engine, without any UI: finding videos (yt-dlp), subscriptions (channel feeds), Return YouTube
Dislike, SponsorBlock, downloads, history and settings. No Google account: everything is kept on this PC.

yt-dlp does the talking to the site. It changes often, so GlassTube keeps its own up-to-date copy in
~/.local/share/glasstube (the system one is the fallback).
"""
import json
import os
import re
import shutil
import sys
import threading
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from pathlib import Path

HOME = Path.home()
if sys.platform == "win32":  # Windows: AppData, where Windows apps keep theirs
    DATA = Path(os.environ.get("LOCALAPPDATA", HOME / "AppData/Local")) / "GlassTube"
    CONF = Path(os.environ.get("APPDATA", HOME / "AppData/Roaming")) / "GlassTube"
else:
    DATA = Path(os.environ.get("XDG_DATA_HOME", HOME / ".local/share")) / "glasstube"
    CONF = Path(os.environ.get("XDG_CONFIG_HOME", HOME / ".config")) / "glasstube"
UA = "Mozilla/5.0 (X11; Linux x86_64; rv:128.0) Gecko/20100101 Firefox/128.0"
YTDLP_URL = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp"
YTDLP_SUMS = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/SHA2-256SUMS"

DEFAULTS = {
    "theme": "dark",            # dark, light, black (OLED)
    "quality": 1080,            # default playback quality (height)
    "autoplay": True,           # play the next video when one ends
    "background_play": True,    # keep playing when the window is minimised
    "gesture_brightness": True,  # swipe up/down on the left of the video: screen brightness
    "gesture_volume": True,     # ...on the right: volume
    "gesture_seek": True,       # swipe sideways: seek
    "double_tap_seek": 10,      # seconds; 0 = off
    "speed": 1.0,
    "sponsorblock": True,
    "sponsorblock_categories": ["sponsor", "selfpromo", "interaction", "intro", "outro"],
    "dislikes": True,           # Return YouTube Dislike
    "hide_shorts": False,
    "captions": False,
    "captions_lang": "en",
    "resume": True,             # carry on where you left off
    "download_dir": str(HOME / "Videos" / "GlassTube"),
    "download_format": "mp4",   # mp4 (plays everywhere, up to 1080p), best (4K, webm/mkv), audio
    "region": "",
    "browser_cookies": False,   # (old) use Brave's YouTube sign-in: now signin_browser = "brave"
    "signin_browser": "",       # your YouTube sign-in, borrowed from this browser: firefox, brave, chrome, edge…
    "subs_synced": 0,           # when your YouTube subscriptions were last brought in (they're checked daily)
    "update_engine": True,      # keep yt-dlp current from its official releases (YouTube changes often)
}

TOPICS = ["Trending", "Music", "Gaming", "News", "Tech", "Sports", "Podcasts", "Movies", "Live"]


# ---------------------------------------------------------------- storage

class Store:
    """Small JSON files: settings, subscriptions, history, watch later, resume points"""

    def __init__(self, data=DATA, conf=CONF):
        self.data, self.conf = Path(data), Path(conf)
        self.lock = threading.Lock()

    def _read(self, path, default):
        try:
            return json.loads(path.read_text())
        except (OSError, ValueError):
            return default

    def _write(self, path, value):
        with self.lock:
            path.parent.mkdir(parents=True, exist_ok=True)
            tmp = path.with_suffix(".tmp")
            tmp.write_text(json.dumps(value, indent=1))
            tmp.replace(path)

    # settings
    def settings(self):
        s = dict(DEFAULTS)
        s.update(self._read(self.conf / "settings.json", {}))
        return s

    def set_setting(self, key, value):
        cur = self._read(self.conf / "settings.json", {})
        cur[key] = value
        self._write(self.conf / "settings.json", cur)

    # lists of videos/channels
    def _list(self, name):
        return self._read(self.data / f"{name}.json", [])

    def _save_list(self, name, items):
        self._write(self.data / f"{name}.json", items)

    def subscriptions(self):
        return self._list("subscriptions")

    def subscribed(self, channel_id):
        return any(s.get("id") == channel_id for s in self.subscriptions())

    def subscribe(self, channel_id, name, avatar=""):
        subs = [s for s in self.subscriptions() if s.get("id") != channel_id]
        subs.append({"id": channel_id, "name": name, "avatar": avatar})
        self._save_list("subscriptions", sorted(subs, key=lambda s: s["name"].lower()))

    def unsubscribe(self, channel_id):
        self._save_list("subscriptions", [s for s in self.subscriptions() if s.get("id") != channel_id])

    def add_subscriptions(self, channels):
        """adds channels ({id, name, avatar}) not here yet; returns how many were new"""
        subs = self.subscriptions()
        have = {s.get("id") for s in subs}
        new = [c for c in channels if c.get("id") and c["id"] not in have]
        for c in new:
            have.add(c["id"])
            subs.append({"id": c["id"], "name": c.get("name") or c["id"], "avatar": c.get("avatar", "")})
        if new:
            self._save_list("subscriptions", sorted(subs, key=lambda s: s["name"].lower()))
        return len(new)

    def signin_browser(self):
        s = self.settings()
        return s.get("signin_browser") or ("brave" if s.get("browser_cookies") else "")

    # signed in with Google inside GlassTube: the sign-in window leaves YouTube's cookies here (only you can read it)
    @property
    def cookie_file(self):
        return self.data / "youtube-cookies.txt"

    def signed_in(self):
        return self.cookie_file.exists()

    def account(self):
        """how GlassTube reaches your YouTube account: "google" (signed in here), a browser's name, or "" """
        return "google" if self.signed_in() else self.signin_browser()

    def save_cookies(self, cookies):
        """cookies: [{domain, name, value, path, secure, expires}] -> a Netscape cookies file for yt-dlp"""
        lines = ["# Netscape HTTP Cookie File", "# GlassTube: your YouTube sign-in"]
        for c in cookies:
            dom = c["domain"]
            lines.append("\t".join([dom, "TRUE" if dom.startswith(".") else "FALSE", c.get("path") or "/",
                                    "TRUE" if c.get("secure") else "FALSE", str(int(c.get("expires") or 0)),
                                    c["name"], c["value"]]))
        self.data.mkdir(parents=True, exist_ok=True)
        tmp = self.cookie_file.with_suffix(".tmp")
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w") as f:
            f.write("\n".join(lines) + "\n")
        tmp.replace(self.cookie_file)

    def sign_out(self):
        try:
            self.cookie_file.unlink()
        except OSError:
            pass

    def history(self):
        return self._list("history")

    def add_history(self, video):
        h = [v for v in self.history() if v.get("id") != video.get("id")]
        h.insert(0, slim(video))
        self._save_list("history", h[:400])

    def clear_history(self):
        self._save_list("history", [])

    def watch_later(self):
        return self._list("watch_later")

    def toggle_watch_later(self, video):
        wl = self.watch_later()
        if any(v.get("id") == video.get("id") for v in wl):
            wl = [v for v in wl if v.get("id") != video.get("id")]
            on = False
        else:
            wl.insert(0, slim(video))
            on = True
        self._save_list("watch_later", wl)
        return on

    def positions(self):
        return self._read(self.data / "positions.json", {})

    def set_position(self, vid, seconds, duration):
        pos = self.positions()
        if duration and (seconds < 15 or seconds > duration - 20):
            pos.pop(vid, None)  # barely started or finished: start from the top next time
        else:
            pos[vid] = int(seconds)
        if len(pos) > 500:
            pos = dict(list(pos.items())[-500:])
        self._write(self.data / "positions.json", pos)


# ---------------------------------------------------------------- shapes

def slim(v):
    """the fields a video card needs"""
    keys = ("id", "title", "channel", "channel_id", "duration", "views", "published", "thumbnail", "live")
    return {k: v.get(k) for k in keys if v.get(k) is not None}


def thumb(vid, quality="hqdefault"):
    return f"https://i.ytimg.com/vi/{vid}/{quality}.jpg"


def human_count(n):
    if n is None:
        return ""
    n = float(n)
    for unit, div in (("B", 1e9), ("M", 1e6), ("K", 1e3)):
        if n >= div:
            v = n / div
            return (f"{v:.1f}".rstrip("0").rstrip(".") if v < 10 else f"{v:.0f}") + unit
    return f"{int(n)}"


def human_duration(sec):
    if not sec:
        return ""
    sec = int(sec)
    h, m, s = sec // 3600, sec % 3600 // 60, sec % 60
    return f"{h}:{m:02d}:{s:02d}" if h else f"{m}:{s:02d}"


def human_age(ts):
    """'3 days ago' from a unix time"""
    if not ts:
        return ""
    d = max(0, time.time() - float(ts))
    for name, size in (("year", 31536000), ("month", 2592000), ("week", 604800), ("day", 86400),
                       ("hour", 3600), ("minute", 60)):
        if d >= size:
            n = int(d // size)
            return f"{n} {name}{'s' if n != 1 else ''} ago"
    return "just now"


def from_flat(e):
    """a yt-dlp 'flat' entry (search results, channel lists) as a card"""
    vid = e.get("id") or ""
    url = e.get("url") or ""
    if not vid or len(vid) != 11 or e.get("ie_key") not in (None, "Youtube"):
        return None
    ts = e.get("timestamp") or e.get("release_timestamp")
    if not ts and e.get("upload_date"):
        try:
            ts = time.mktime(time.strptime(e["upload_date"], "%Y%m%d"))
        except ValueError:
            ts = None
    return {
        "id": vid,
        "title": e.get("title") or "",
        "channel": e.get("channel") or e.get("uploader") or "",
        "channel_id": e.get("channel_id") or "",
        "duration": e.get("duration") or 0,
        "views": e.get("view_count"),
        "published": ts,
        "thumbnail": thumb(vid),
        "live": bool(e.get("live_status") == "is_live" or e.get("is_live")),
        "short": "/shorts/" in url,
    }


def drop_shorts(videos, hide):
    if not hide:
        return videos
    return [v for v in videos if not v.get("short") and not (0 < (v.get("duration") or 0) <= 60)]


# ---------------------------------------------------------------- yt-dlp

class YtDlp:
    """Loads yt-dlp (our fresh copy first) and keeps it up to date in the background"""

    def __init__(self, data=DATA, settings=None, cookies=None):
        self.settings = settings or (lambda: {})
        self.cookies = cookies or (lambda: "")
        self.data = Path(data)
        self.path = self.data / "yt-dlp"
        self._mod = None

    def module(self):
        if self._mod is None:
            if self.path.exists() and str(self.path) not in sys.path:
                sys.path.insert(0, str(self.path))  # the release file is a zip of the package
            try:
                import yt_dlp
            except ImportError:
                sys.path = [p for p in sys.path if p != str(self.path)]
                import yt_dlp
            self._mod = yt_dlp
        return self._mod

    def version(self):
        try:
            return self.module().version.__version__
        except Exception:
            return "missing"

    def update(self, max_age_days=3):
        """fetch the latest release if ours is missing or older than a few days (used next start)"""
        try:
            if self.path.exists() and time.time() - self.path.stat().st_mtime < max_age_days * 86400:
                return False
            self.data.mkdir(parents=True, exist_ok=True)
            tmp = self.path.with_suffix(".new")
            req = urllib.request.Request(YTDLP_URL, headers={"User-Agent": UA})
            with urllib.request.urlopen(req, timeout=60) as r, open(tmp, "wb") as f:
                shutil.copyfileobj(r, f)
            if tmp.stat().st_size < 1_000_000 or not self._checksum_ok(tmp):
                tmp.unlink()
                return False
            tmp.chmod(0o755)
            tmp.replace(self.path)
            return True
        except OSError:
            return False

    @staticmethod
    def _checksum_ok(path):
        """the file matches the release's published SHA-256 (no half or damaged downloads)"""
        import hashlib
        req = urllib.request.Request(YTDLP_SUMS, headers={"User-Agent": UA})
        with urllib.request.urlopen(req, timeout=30) as r:
            sums = r.read().decode()
        want = next((ln.split()[0] for ln in sums.splitlines() if ln.strip().endswith(" yt-dlp")), "")
        return bool(want) and hashlib.sha256(path.read_bytes()).hexdigest() == want

    def opts(self, **extra):
        o = {
            "quiet": True, "no_warnings": True, "noprogress": True, "skip_download": True,
            "socket_timeout": 20, "http_headers": {"User-Agent": UA},
            # YouTube's player needs a JavaScript runtime now (Node.js is part of Gill(OS))
            "js_runtimes": {"deno": {}, "node": {}},
            "remote_components": ["ejs:github"],
        }
        s = self.settings()
        browser = s.get("signin_browser") or ("brave" if s.get("browser_cookies") else "")
        if self.cookies():  # signed in with Google inside GlassTube
            o["cookiefile"] = self.cookies()
        elif browser:
            o["cookiesfrombrowser"] = (browser,)
        o.update(extra)
        return o

    def extract(self, url, flat=False, **extra):
        y = self.module()
        o = self.opts(**extra)
        if flat:
            o["extract_flat"] = "in_playlist"
        with y.YoutubeDL(o) as ydl:
            return ydl.extract_info(url, download=False)


# ---------------------------------------------------------------- the engine

class Tube:
    def __init__(self, store=None, ytdlp=None, fetch=None):
        self.store = store or Store()
        self.yt = ytdlp or YtDlp(settings=self.store.settings,
                                 cookies=lambda: str(self.store.cookie_file) if self.store.signed_in() else "")
        self.fetch = fetch or self._fetch
        s = self.store.settings()
        if s.get("browser_cookies") and not s.get("signin_browser"):  # the old Brave switch
            self.store.set_setting("signin_browser", "brave")
            self.store.set_setting("browser_cookies", False)

    @staticmethod
    def _fetch(url, timeout=12):
        req = urllib.request.Request(url, headers={"User-Agent": UA})
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read().decode("utf-8", "replace")

    # ---- lists of videos
    def search(self, query, count=36):
        q = query.strip()
        if not q:
            return []
        if q.lower() == "trending":
            q = "trending today"
        elif q.lower() == "live":
            return self.live()
        info = self.yt.extract(f"ytsearch{count}:{q}", flat=True)
        vids = [v for v in (from_flat(e) for e in info.get("entries") or []) if v]
        return drop_shorts(vids, self.store.settings().get("hide_shorts"))

    def live(self):
        # live streams: a search filtered to "Live" (sp=EgJAAQ%3D%3D)
        url = "https://www.youtube.com/results?search_query=live&sp=EgJAAQ%253D%253D"
        info = self.yt.extract(url, flat=True, playlistend=30)
        return [v for v in (from_flat(e) for e in info.get("entries") or []) if v]

    def channel(self, channel_id):
        url = f"https://www.youtube.com/channel/{channel_id}/videos"
        info = self.yt.extract(url, flat=True, playlistend=40)
        vids = [v for v in (from_flat(e) for e in info.get("entries") or []) if v]
        for v in vids:
            v.setdefault("channel", info.get("channel") or info.get("uploader") or "")
            v["channel"] = v["channel"] or info.get("channel") or ""
            v["channel_id"] = channel_id
        avatar = ""
        for t in info.get("thumbnails") or []:
            if t.get("id") in ("avatar_uncropped", "7") or "avatar" in str(t.get("id")):
                avatar = t.get("url") or avatar
        return {
            "id": channel_id,
            "name": info.get("channel") or info.get("uploader") or "",
            "followers": human_count(info.get("channel_follower_count")),
            "description": (info.get("description") or "")[:600],
            "avatar": avatar,
            "subscribed": self.store.subscribed(channel_id),
            "videos": drop_shorts(vids, self.store.settings().get("hide_shorts")),
        }

    def channel_feed(self, channel_id):
        """a channel's newest videos from its public feed (fast, no yt-dlp)"""
        xml = self.fetch(f"https://www.youtube.com/feeds/videos.xml?channel_id={channel_id}")
        return parse_feed(xml)

    def subscriptions_feed(self):
        subs = self.store.subscriptions()
        out, lock = [], threading.Lock()

        def one(s):
            try:
                vids = self.channel_feed(s["id"])
            except Exception:
                return
            with lock:
                out.extend(vids)
        threads = [threading.Thread(target=one, args=(s,), daemon=True) for s in subs]
        for i in range(0, len(threads), 8):  # eight at a time
            batch = threads[i:i + 8]
            for t in batch:
                t.start()
            for t in batch:
                t.join(20)
        out.sort(key=lambda v: v.get("published") or 0, reverse=True)
        return drop_shorts(out, self.store.settings().get("hide_shorts"))[:120]

    def import_subscriptions(self):
        """your YouTube account's subscriptions (through the browser you're signed in with), added here"""
        browser = self.store.account()
        if not browser:
            raise ValueError("Sign in with Google first (Settings › YouTube account)")
        try:
            info = self.yt.extract("https://www.youtube.com/feed/channels", flat=True)
        except Exception as e:
            msg = str(e)
            if browser == "google":
                raise ValueError("YouTube didn't accept the sign-in: sign out and sign in again "
                                 "(Settings › YouTube account)") from e
            if sys.platform == "win32" and browser != "firefox":
                raise ValueError("Windows locks the sign-in of Chrome, Edge and Brave: sign in to YouTube in "
                                 "Firefox and choose Firefox, or import a Google Takeout file") from e
            if "cookie" in msg.lower() or "browser" in msg.lower() or "could not find" in msg.lower():
                raise ValueError(f"Couldn't read {browser.title()}'s YouTube sign-in. Is it installed, and are you "
                                 "signed in on youtube.com there? (Close the browser and try again.)") from e
            raise
        channels = []
        for e in (info or {}).get("entries") or []:
            cid = e.get("channel_id") or e.get("id") or ""
            if not re.fullmatch(r"UC[\w-]{22}", cid):
                continue
            thumbs = e.get("thumbnails") or []
            avatar = (thumbs[-1].get("url") or "") if thumbs else ""
            if avatar.startswith("//"):
                avatar = "https:" + avatar
            channels.append({"id": cid, "name": e.get("channel") or e.get("title") or cid, "avatar": avatar})
        if not channels:
            where = "GlassTube (sign in again)" if browser == "google" else browser.title()
            raise ValueError(f"YouTube didn't show any subscriptions: check you're signed in, in {where}")
        added = self.store.add_subscriptions(channels)
        self.store.set_setting("subs_synced", int(time.time()))
        return {"found": len(channels), "added": added}

    def import_takeout(self, path):
        """subscriptions.csv from Google Takeout (YouTube and YouTube Music › subscriptions)"""
        import csv
        text = Path(path).read_text(encoding="utf-8-sig", errors="replace")
        channels = []
        for row in csv.reader(text.splitlines()):
            cid = next((c.strip() for c in row if re.fullmatch(r"UC[\w-]{22}", c.strip())), "")
            if not cid:
                continue
            others = [c.strip() for c in row if c.strip() and c.strip() != cid and not c.strip().startswith("http")]
            channels.append({"id": cid, "name": others[-1] if others else cid})
        if not channels:
            raise ValueError("That file has no channels: choose subscriptions.csv from your Google Takeout")
        return {"found": len(channels), "added": self.store.add_subscriptions(channels)}

    def sync_subscriptions(self, max_age=24 * 3600):
        """once a day, bring in channels you subscribed to on YouTube since (signed in through a browser)"""
        if not self.store.account():
            return None
        if time.time() - (self.store.settings().get("subs_synced") or 0) < max_age:
            return None
        try:
            return self.import_subscriptions()
        except Exception:
            self.store.set_setting("subs_synced", int(time.time()))  # try again tomorrow
            return None

    def home(self):
        """signed in with Google: your YouTube recommendations; otherwise subscriptions first, then trending"""
        if self.store.signed_in():
            try:
                info = self.yt.extract(":ytrec", flat=True, playlistend=48)
                vids = drop_shorts([v for v in (from_flat(e) for e in info.get("entries") or []) if v],
                                   self.store.settings().get("hide_shorts"))
                if vids:
                    return vids
            except Exception:
                pass  # fall back to the feed below
        if self.store.subscriptions():
            feed = self.subscriptions_feed()
            if feed:
                return feed
        return self.search("trending today")

    # ---- one video
    def video(self, vid):
        info = self.yt.extract(f"https://www.youtube.com/watch?v={vid}")
        s = self.store.settings()
        v = {
            "id": vid,
            "title": info.get("title") or "",
            "channel": info.get("channel") or info.get("uploader") or "",
            "channel_id": info.get("channel_id") or "",
            "channel_followers": human_count(info.get("channel_follower_count")),
            "description": info.get("description") or "",
            "duration": info.get("duration") or 0,
            "views": info.get("view_count"),
            "likes": info.get("like_count"),
            "published": info.get("timestamp") or info.get("release_timestamp"),
            "thumbnail": thumb(vid, "maxresdefault"),
            "live": bool(info.get("is_live")),
            "chapters": [{"start": c.get("start_time", 0), "title": c.get("title", "")}
                         for c in info.get("chapters") or []],
            "qualities": qualities(info),
            "subscribed": self.store.subscribed(info.get("channel_id") or ""),
            "watch_later": any(w.get("id") == vid for w in self.store.watch_later()),
            "resume": self.store.positions().get(vid, 0) if s.get("resume") else 0,
        }
        v["stream"] = pick_streams(info, s.get("quality", 1080))
        v["captions"] = captions(info, s.get("captions_lang", "en"))
        self._last = info
        return v

    def streams(self, quality):
        info = getattr(self, "_last", None)
        return pick_streams(info, quality) if info else None

    def related(self, video):
        """'Up next': more from the channel and videos like this one"""
        words = " ".join(re.findall(r"[\w']+", video.get("title", ""))[:6])
        found = []
        try:
            found = self.search(words, count=20)
        except Exception:
            pass
        return [v for v in found if v.get("id") != video.get("id")][:18]

    def comments(self, vid, count=40):
        info = self.yt.extract(f"https://www.youtube.com/watch?v={vid}", getcomments=True,
                               extractor_args={"youtube": {"max_comments": [str(count), str(count), "0", "0"],
                                                           "comment_sort": ["top"]}})
        out = []
        for c in info.get("comments") or []:
            if c.get("parent") not in (None, "root"):
                continue
            out.append({"author": c.get("author") or "", "text": c.get("text") or "",
                        "likes": human_count(c.get("like_count")), "age": human_age(c.get("timestamp")),
                        "avatar": c.get("author_thumbnail") or ""})
        return out

    # ---- extras
    def dislikes(self, vid):
        if not self.store.settings().get("dislikes"):
            return None
        try:
            d = json.loads(self.fetch(f"https://returnyoutubedislikeapi.com/votes?videoId={vid}", timeout=6))
            return {"likes": d.get("likes"), "dislikes": d.get("dislikes")}
        except Exception:
            return None

    def sponsor_segments(self, vid):
        s = self.store.settings()
        if not s.get("sponsorblock"):
            return []
        cats = json.dumps(s.get("sponsorblock_categories") or ["sponsor"])
        url = f"https://sponsor.ajay.app/api/skipSegments?videoID={vid}&categories={urllib.parse.quote(cats)}"
        try:
            data = json.loads(self.fetch(url, timeout=6))
        except Exception:
            return []  # (404 = no segments)
        return [{"start": seg["segment"][0], "end": seg["segment"][1], "category": seg.get("category", "")}
                for seg in data if isinstance(seg, dict) and seg.get("segment")]

    # ---- downloads
    def download(self, vid, title, kind, quality, progress, done):
        """kind: mp4 (up to 1080p, plays everywhere), best (up to 4K, webm/mkv), audio (m4a)"""
        s = self.store.settings()
        q = int(quality or s.get("quality") or 1080)
        if kind == "audio":
            folder = Path(s.get("download_dir")).parent.parent / "Music" / "GlassTube"
            fmt = "ba[ext=m4a]/ba"
        elif kind == "best":
            folder = Path(s.get("download_dir"))
            fmt = f"bv*[height<={q}]+ba/b[height<={q}]/b"
        else:
            folder = Path(s.get("download_dir"))
            fmt = f"bv*[height<={min(q, 1080)}][ext=mp4]+ba[ext=m4a]/b[height<={min(q, 1080)}][ext=mp4]/b"
        folder.mkdir(parents=True, exist_ok=True)
        y = self.yt.module()

        def hook(d):
            if d.get("status") == "downloading":
                total = d.get("total_bytes") or d.get("total_bytes_estimate") or 0
                pct = (d.get("downloaded_bytes", 0) * 100 / total) if total else 0
                progress(pct, d.get("_speed_str", "").strip(), d.get("_eta_str", "").strip())
        opts = self.yt.opts(skip_download=False, format=fmt, outtmpl=str(folder / "%(title).150B [%(id)s].%(ext)s"),
                            progress_hooks=[hook], writethumbnail=False, noplaylist=True, continuedl=True,
                            merge_output_format="mp4" if kind == "mp4" else None, overwrites=False)
        if kind == "mp4":
            opts["merge_output_format"] = "mp4"
        else:
            opts.pop("merge_output_format", None)
        try:
            with y.YoutubeDL(opts) as ydl:
                info = ydl.extract_info(f"https://www.youtube.com/watch?v={vid}", download=True)
                path = ydl.prepare_filename(info)
                for c in (info.get("requested_downloads") or []):
                    path = c.get("filepath") or path
            meta = {"id": vid, "title": title, "path": path, "kind": kind, "when": int(time.time())}
            items = [m for m in self.store._list("downloads") if m.get("path") != path]
            items.insert(0, meta)
            self.store._save_list("downloads", items[:500])
            done(True, path)
        except Exception as e:
            done(False, str(e).splitlines()[0][:200] if str(e) else "Download failed")

    def downloads(self):
        items = []
        for m in self.store._list("downloads"):
            p = Path(m.get("path", ""))
            if p.exists():
                m["size"] = human_count(p.stat().st_size).replace("K", " KB").replace("M", " MB").replace("B", " GB") \
                    if p.stat().st_size >= 1000 else f"{p.stat().st_size} B"
                m["thumbnail"] = thumb(m["id"])
                items.append(m)
        return items


# ---------------------------------------------------------------- pieces

def parse_feed(xml):
    ns = {"a": "http://www.w3.org/2005/Atom", "yt": "http://www.youtube.com/xml/schemas/2015",
          "media": "http://search.yahoo.com/mrss/"}
    root = ET.fromstring(xml)
    channel = (root.findtext("a:title", "", ns) or "").strip()
    cid = root.findtext("yt:channelId", "", ns) or ""
    out = []
    for e in root.findall("a:entry", ns):
        vid = e.findtext("yt:videoId", "", ns)
        if not vid:
            continue
        published = e.findtext("a:published", "", ns)
        ts = None
        if published:
            try:
                from datetime import datetime
                ts = datetime.fromisoformat(published.replace("Z", "+00:00")).timestamp()
            except ValueError:
                ts = None
        stats = e.find("media:group/media:community/media:statistics", ns)
        link = e.find("a:link", ns)
        href = link.get("href", "") if link is not None else ""
        out.append({
            "id": vid, "title": e.findtext("a:title", "", ns), "channel": channel, "channel_id": cid,
            "duration": 0, "views": int(stats.get("views")) if stats is not None and stats.get("views") else None,
            "published": ts, "thumbnail": thumb(vid), "live": False, "short": "/shorts/" in href,
        })
    return out


def qualities(info):
    hs = sorted({f.get("height") for f in info.get("formats") or []
                 if f.get("vcodec") not in (None, "none") and f.get("height")}, reverse=True)
    return [h for h in hs if h >= 144]


def pick_streams(info, quality):
    """the video and audio to play: the best video up to the chosen height (VP9/AV1 first, they decode
    with fewer codecs installed) and the best audio"""
    if not info:
        return None
    if info.get("is_live") and info.get("url"):
        return {"video": info["url"], "audio": "", "height": 0, "headers": info.get("http_headers") or {}}
    fmts = info.get("formats") or []
    q = int(quality or 1080)

    def vscore(f):
        codec = (f.get("vcodec") or "")
        pref = 2 if codec.startswith(("vp09", "vp9")) else 1 if codec.startswith("av01") else 0
        return (f.get("height") or 0, pref, f.get("fps") or 0, f.get("tbr") or 0)
    video = [f for f in fmts if f.get("vcodec") not in (None, "none") and f.get("acodec") in (None, "none")
             and f.get("url") and (f.get("height") or 0) <= q and f.get("protocol", "https").startswith("http")]
    audio = [f for f in fmts if f.get("acodec") not in (None, "none") and f.get("vcodec") in (None, "none")
             and f.get("url") and f.get("protocol", "https").startswith("http")]
    if video and audio:
        v = max(video, key=vscore)
        a = max(audio, key=lambda f: ((f.get("language_preference") or 0) >= 0, f.get("abr") or 0))
        return {"video": v["url"], "audio": a["url"], "height": v.get("height") or 0,
                "headers": v.get("http_headers") or info.get("http_headers") or {}}
    muxed = [f for f in fmts if f.get("vcodec") not in (None, "none") and f.get("acodec") not in (None, "none")
             and f.get("url")]
    if muxed:
        m = max(muxed, key=lambda f: ((f.get("height") or 0) <= q, f.get("height") or 0))
        return {"video": m["url"], "audio": "", "height": m.get("height") or 0,
                "headers": m.get("http_headers") or {}}
    return {"video": info.get("url") or "", "audio": "", "height": 0, "headers": info.get("http_headers") or {}}


def captions(info, lang):
    """a WebVTT captions URL in the wanted language (the uploader's first, then automatic)"""
    for key in ("subtitles", "automatic_captions"):
        subs = info.get(key) or {}
        for code in (lang, lang.split("-")[0], f"{lang}-orig"):
            for track in subs.get(code) or []:
                if track.get("ext") == "vtt" and track.get("url"):
                    return track["url"]
    return ""
