"""GlassTube's engine (no network, no Qt)"""
import json
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "files/system/usr/share/gill-osaab/glasstube"))
import tube_core as t  # noqa: E402

FEED = """<?xml version="1.0" encoding="UTF-8"?>
<feed xmlns:yt="http://www.youtube.com/xml/schemas/2015" xmlns:media="http://search.yahoo.com/mrss/"
      xmlns="http://www.w3.org/2005/Atom">
 <yt:channelId>UCabc</yt:channelId>
 <title>Gill Labs</title>
 <entry>
  <yt:videoId>AAAAAAAAAAA</yt:videoId>
  <title>First video</title>
  <link rel="alternate" href="https://www.youtube.com/watch?v=AAAAAAAAAAA"/>
  <published>2026-11-20T10:00:00+00:00</published>
  <media:group><media:community><media:statistics views="12345"/></media:community></media:group>
 </entry>
 <entry>
  <yt:videoId>BBBBBBBBBBB</yt:videoId>
  <title>A short</title>
  <link rel="alternate" href="https://www.youtube.com/shorts/BBBBBBBBBBB"/>
  <published>2026-11-21T10:00:00+00:00</published>
 </entry>
</feed>"""

INFO = {
    "formats": [
        {"format_id": "18", "vcodec": "avc1", "acodec": "mp4a", "height": 360, "url": "muxed360", "protocol": "https"},
        {"format_id": "137", "vcodec": "avc1.640028", "acodec": "none", "height": 1080, "url": "h264-1080", "protocol": "https", "fps": 30},
        {"format_id": "248", "vcodec": "vp9", "acodec": "none", "height": 1080, "url": "vp9-1080", "protocol": "https", "fps": 30},
        {"format_id": "313", "vcodec": "vp9", "acodec": "none", "height": 2160, "url": "vp9-2160", "protocol": "https", "fps": 30},
        {"format_id": "247", "vcodec": "vp9", "acodec": "none", "height": 720, "url": "vp9-720", "protocol": "https", "fps": 30},
        {"format_id": "140", "vcodec": "none", "acodec": "mp4a", "abr": 128, "url": "aac", "protocol": "https"},
        {"format_id": "251", "vcodec": "none", "acodec": "opus", "abr": 160, "url": "opus", "protocol": "https"},
        {"format_id": "hls", "vcodec": "vp9", "acodec": "none", "height": 1440, "url": "m3u8", "protocol": "m3u8_native"},
    ],
    "subtitles": {},
    "automatic_captions": {"en": [{"ext": "json3", "url": "j"}, {"ext": "vtt", "url": "auto-en.vtt"}]},
}


class Shapes(unittest.TestCase):
    def test_feed(self):
        vids = t.parse_feed(FEED)
        self.assertEqual([v["id"] for v in vids], ["AAAAAAAAAAA", "BBBBBBBBBBB"])
        self.assertEqual(vids[0]["channel"], "Gill Labs")
        self.assertEqual(vids[0]["channel_id"], "UCabc")
        self.assertEqual(vids[0]["views"], 12345)
        self.assertTrue(vids[1]["short"])
        self.assertEqual(t.drop_shorts(vids, True)[0]["id"], "AAAAAAAAAAA")
        self.assertEqual(len(t.drop_shorts(vids, True)), 1)
        self.assertEqual(len(t.drop_shorts(vids, False)), 2)

    def test_flat_entry(self):
        v = t.from_flat({"id": "CCCCCCCCCCC", "title": "x", "channel": "c", "duration": 30, "view_count": 5,
                         "url": "https://www.youtube.com/shorts/CCCCCCCCCCC"})
        self.assertTrue(v["short"])
        self.assertTrue(v["thumbnail"].endswith("/CCCCCCCCCCC/hqdefault.jpg"))
        self.assertIsNone(t.from_flat({"id": "UCchannelid1234567890", "ie_key": "YoutubeTab"}))  # a channel, not a video

    def test_streams(self):
        s = t.pick_streams(INFO, 1080)
        self.assertEqual(s["video"], "vp9-1080")  # VP9 over H.264 at the same height
        self.assertEqual(s["audio"], "opus")      # the better audio
        self.assertEqual(t.pick_streams(INFO, 4000)["video"], "vp9-2160")
        self.assertEqual(t.pick_streams(INFO, 720)["video"], "vp9-720")
        self.assertEqual(t.qualities(INFO), [2160, 1440, 1080, 720, 360])
        live = t.pick_streams({"is_live": True, "url": "live.m3u8"}, 1080)
        self.assertEqual(live["video"], "live.m3u8")

    def test_captions(self):
        self.assertEqual(t.captions(INFO, "en"), "auto-en.vtt")
        self.assertEqual(t.captions(INFO, "de"), "")

    def test_human(self):
        self.assertEqual(t.human_count(1234), "1.2K")
        self.assertEqual(t.human_count(15_300_000), "15M")
        self.assertEqual(t.human_duration(3725), "1:02:05")
        self.assertEqual(t.human_duration(65), "1:05")
        self.assertEqual(t.human_age(time.time() - 3 * 86400), "3 days ago")


class StoreTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.s = t.Store(Path(self.tmp.name) / "data", Path(self.tmp.name) / "conf")

    def tearDown(self):
        self.tmp.cleanup()

    def test_settings(self):
        self.assertEqual(self.s.settings()["theme"], "dark")
        self.assertTrue(self.s.settings()["gesture_brightness"])
        self.s.set_setting("gesture_brightness", False)
        self.s.set_setting("theme", "black")
        self.assertFalse(self.s.settings()["gesture_brightness"])
        self.assertEqual(self.s.settings()["theme"], "black")

    def test_lists(self):
        v = {"id": "AAAAAAAAAAA", "title": "t", "junk": 1}
        self.assertTrue(self.s.toggle_watch_later(v))
        self.assertNotIn("junk", self.s.watch_later()[0])
        self.assertFalse(self.s.toggle_watch_later(v))
        self.s.add_history(v)
        self.s.add_history({"id": "B"})
        self.s.add_history(v)
        self.assertEqual([h["id"] for h in self.s.history()], ["AAAAAAAAAAA", "B"])
        self.s.subscribe("UC2", "beta")
        self.s.subscribe("UC1", "Alpha")
        self.assertEqual([x["name"] for x in self.s.subscriptions()], ["Alpha", "beta"])
        self.assertTrue(self.s.subscribed("UC1"))
        self.s.unsubscribe("UC1")
        self.assertFalse(self.s.subscribed("UC1"))

    def test_positions(self):
        self.s.set_position("v", 120, 600)
        self.assertEqual(self.s.positions()["v"], 120)
        self.s.set_position("v", 590, 600)  # finished: start from the top next time
        self.assertNotIn("v", self.s.positions())
        self.s.set_position("w", 5, 600)
        self.assertNotIn("w", self.s.positions())


class FakeYt:
    def __init__(self, entries):
        self.entries = entries
        self.urls = []

    def extract(self, url, flat=False, **kw):
        self.urls.append(url)
        return {"entries": self.entries}


class Engine(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = t.Store(Path(self.tmp.name) / "d", Path(self.tmp.name) / "c")
        self.calls = []

        def fetch(url, timeout=12):
            self.calls.append(url)
            if "sponsor.ajay.app" in url:
                return json.dumps([{"segment": [10.5, 40.0], "category": "sponsor"}])
            if "returnyoutubedislike" in url:
                return json.dumps({"likes": 100, "dislikes": 7})
            if "feeds/videos.xml" in url:
                return FEED
            raise OSError("offline")
        self.yt = FakeYt([{"id": "DDDDDDDDDDD", "title": "found", "duration": 300},
                          {"id": "EEEEEEEEEEE", "title": "short", "duration": 40}])
        self.tube = t.Tube(self.store, self.yt, fetch)

    def tearDown(self):
        self.tmp.cleanup()

    def test_search_and_shorts(self):
        self.assertEqual(len(self.tube.search("cats")), 2)
        self.store.set_setting("hide_shorts", True)
        self.assertEqual([v["id"] for v in self.tube.search("cats")], ["DDDDDDDDDDD"])
        self.assertTrue(self.yt.urls[-1].startswith("ytsearch"))
        self.assertEqual(self.tube.search("  "), [])

    def test_extras(self):
        self.assertEqual(self.tube.sponsor_segments("x"), [{"start": 10.5, "end": 40.0, "category": "sponsor"}])
        self.assertEqual(self.tube.dislikes("x"), {"likes": 100, "dislikes": 7})
        self.store.set_setting("sponsorblock", False)
        self.store.set_setting("dislikes", False)
        self.assertEqual(self.tube.sponsor_segments("x"), [])
        self.assertIsNone(self.tube.dislikes("x"))

    def test_home_uses_subscriptions(self):
        self.assertEqual(self.tube.home()[0]["id"], "DDDDDDDDDDD")  # nothing subscribed: trending search
        self.store.subscribe("UCabc", "Gill Labs")
        feed = self.tube.home()
        self.assertEqual(feed[0]["id"], "BBBBBBBBBBB")  # newest first
        self.assertTrue(any("channel_id=UCabc" in u for u in self.calls))


    def test_your_youtube_subscriptions(self):
        ch = lambda n: "UC" + n * 22
        self.yt.entries = [
            {"_type": "url", "id": ch("a"), "channel_id": ch("a"), "channel": "Alpha",
             "thumbnails": [{"url": "//yt3.ggpht.com/small"}, {"url": "//yt3.ggpht.com/big"}]},
            {"_type": "url", "id": ch("b"), "channel_id": ch("b"), "title": "Beta"},
            {"_type": "url", "id": "not-a-channel", "title": "skip me"},
        ]
        with self.assertRaises(ValueError):  # no browser chosen yet
            self.tube.import_subscriptions()
        self.store.set_setting("signin_browser", "firefox")
        self.store.subscribe(ch("b"), "Beta")
        self.assertEqual(self.tube.import_subscriptions(), {"found": 2, "added": 1})
        self.assertEqual(self.yt.urls[-1], "https://www.youtube.com/feed/channels")
        alpha = next(s for s in self.store.subscriptions() if s["id"] == ch("a"))
        self.assertEqual((alpha["name"], alpha["avatar"]), ("Alpha", "https://yt3.ggpht.com/big"))
        self.assertEqual(t.YtDlp(settings=self.store.settings).opts()["cookiesfrombrowser"], ("firefox",))
        # Once a day on its own
        n = len(self.yt.urls)
        self.assertIsNone(self.tube.sync_subscriptions())
        self.store.set_setting("subs_synced", 0)
        self.assertEqual(self.tube.sync_subscriptions(), {"found": 2, "added": 0})
        self.assertEqual(len(self.yt.urls), n + 1)

    def test_takeout_file(self):
        f = Path(self.tmp.name) / "subscriptions.csv"
        f.write_text("\ufeffChannel Id,Channel Url,Channel Title\n"
                     "UCxxxxxxxxxxxxxxxxxxxxx1,http://www.youtube.com/channel/UCxxxxxxxxxxxxxxxxxxxxx1,Ben Cowen\n"
                     "UCyyyyyyyyyyyyyyyyyyyyy2,http://www.youtube.com/channel/UCyyyyyyyyyyyyyyyyyyyyy2,\"Gareth, Soloway\"\n\n",
                     encoding="utf-8")
        self.assertEqual(self.tube.import_takeout(str(f)), {"found": 2, "added": 2})
        self.assertEqual([s["name"] for s in self.store.subscriptions()], ["Ben Cowen", "Gareth, Soloway"])
        self.assertEqual(self.tube.import_takeout(str(f)), {"found": 2, "added": 0})
        bad = Path(self.tmp.name) / "x.csv"
        bad.write_text("nothing,here\n")
        with self.assertRaises(ValueError):
            self.tube.import_takeout(str(bad))

    def test_old_brave_switch_carries_over(self):
        self.store.set_setting("browser_cookies", True)
        tube = t.Tube(self.store, self.yt, lambda u, timeout=12: "")
        self.assertEqual(tube.store.settings()["signin_browser"], "brave")
        self.assertFalse(tube.store.settings()["browser_cookies"])


if __name__ == "__main__":
    unittest.main()
