"""Fake videos for GlassTube's UI tests: no network. GLASSTUBE_FAKE=<this file> glasstube"""
import os
import time
from pathlib import Path

from PySide6.QtGui import QColor, QImage, QLinearGradient, QPainter, QFont

HUES = [350, 270, 200, 30, 140, 300, 10, 220, 180, 60, 320, 100]
WORDS = ["Building a tiny Linux handheld", "Lo-fi beats to code to", "Mountain bike: the hardest descent",
         "Cooking dal makhani at home", "The night sky in 8K", "How diesel engines really work",
         "Top 10 hidden gems on Steam", "Melbourne by drone", "Live: world chess finals",
         "Learn Qt Quick in 20 minutes", "Cricket: final over thriller", "Why glass looks the way it does"]


def picture(folder, i):
    p = Path(folder) / f"thumb{i}.png"
    if not p.exists():
        img = QImage(640, 360, QImage.Format_RGB32)
        g = QLinearGradient(0, 0, 640, 360)
        g.setColorAt(0, QColor.fromHsv(HUES[i % 12], 200, 230))
        g.setColorAt(1, QColor.fromHsv((HUES[i % 12] + 60) % 360, 220, 90))
        pt = QPainter(img)
        pt.fillRect(img.rect(), g)
        pt.setPen(QColor(255, 255, 255, 220))
        f = QFont("Inter", 44)
        f.setBold(True)
        pt.setFont(f)
        pt.drawText(img.rect().adjusted(30, 30, -30, -30), 0x84, WORDS[i % 12].split(":")[0])
        pt.end()
        img.save(str(p))
    return p.as_uri()


def install(core, folder):
    Path(folder).mkdir(parents=True, exist_ok=True)
    video_file = os.environ.get("GLASSTUBE_FAKE_VIDEO", "")
    for i in range(12):  # drawn now: QPainter text isn't safe in the worker threads
        picture(folder, i)

    def vids(n=12, seed=0):
        out = []
        for i in range(n):
            k = (i + seed) % 12
            out.append({"id": f"fakevideo{k:02d}", "title": WORDS[k], "channel": ["Gill Labs", "Glass Media", "Byte Kitchen"][k % 3],
                        "channel_id": f"UCfake{k % 3}", "duration": 61 + k * 377, "views": 1234 * (k + 1) ** 4,
                        "published": time.time() - 3600 * (k + 1) ** 2, "thumbnail": picture(folder, k), "live": k == 8})
        return out

    core.home = lambda: vids()
    core.search = lambda q, count=36: vids(9, 3)
    core.subscriptions_feed = lambda: vids(6, 5)
    core.related = lambda v: vids(8, 2)
    core.dislikes = lambda vid: {"likes": 48213, "dislikes": 912}
    core.sponsor_segments = lambda vid: [{"start": 30, "end": 45, "category": "sponsor"}]
    core.comments = lambda vid, count=40: [{"author": "@viewer%d" % i, "text": "Great video, the glass look is lovely!",
                                            "likes": "1.2K", "age": "2 days ago", "avatar": ""} for i in range(4)]
    core.channel = lambda cid: {"id": cid, "name": "Gill Labs", "followers": "1.2M", "description": "Things we build.",
                                "avatar": "", "subscribed": core.store.subscribed(cid), "videos": vids(12, 1)}

    def video(vid):
        k = int(vid[-2:]) if vid[-2:].isdigit() else 0
        v = vids(12)[k]
        v.update({"description": "A test video for GlassTube.\n\nChapters below.", "likes": 48000,
                  "channel_followers": "1.2M", "chapters": [{"start": 0, "title": "Intro"}, {"start": 8, "title": "The good part"}],
                  "qualities": [2160, 1440, 1080, 720, 480], "subscribed": False, "watch_later": False, "resume": 0,
                  "stream": {"video": video_file, "audio": "", "height": 1080, "headers": {}} if video_file else None,
                  "captions": ""})
        return v
    core.video = video
    core.streams = lambda q: {"video": video_file, "audio": "", "height": q, "headers": {}}
