import io
import json
import tarfile
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from helpers import load

nf = load("usr/bin/gosaab-nowfeed")


def make_tar(path, files, root="Now Feed+"):
    with tarfile.open(path, "w:gz") as tar:
        for name, data in files.items():
            info = tarfile.TarInfo(f"{root}/{name}" if root else name)
            info.size = len(data)
            info.mode = 0o755
            tar.addfile(info, io.BytesIO(data))


class NowFeed(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        home = Path(self.tmp.name)
        self.patch = mock.patch.multiple(
            nf, HOME=home, DATA=home / "data", CONF=home / "conf", APP=home / "data/now-feed-plus",
            BIN=home / "data/now-feed-plus/now-feed-plus", TOKEN=home / "conf/github-token",
            STAMP=home / "conf/installed-release", CHECKED=home / "conf/last-update-check",
            notify=lambda *a, **k: None, log=lambda *a, **k: None)
        self.patch.start()
        self.home = home

    def tearDown(self):
        self.patch.stop()
        self.tmp.cleanup()

    def test_install_from_downloaded_build(self):
        (self.home / "Downloads").mkdir()
        t = self.home / "Downloads/now-feed-plus-linux-x64.tar.gz"
        make_tar(t, {"now-feed-plus": b"#!/bin/sh\n", "now-feed-plus.png": b"png", "lib/libapp.so": b"so"})
        self.assertEqual(nf.downloaded(), t)
        nf.install_tar(t, "desktop-7")
        self.assertTrue(nf.BIN.exists())
        self.assertTrue((nf.APP / "lib/libapp.so").exists())
        self.assertTrue((self.home / "data/icons/hicolor/512x512/apps/now-feed-plus.png").exists())
        self.assertEqual(nf.STAMP.read_text().strip(), "desktop-7")
        # Installing again replaces the old copy.
        make_tar(t, {"now-feed-plus": b"#!/bin/sh\n# v2\n"})
        nf.install_tar(t, "desktop-8")
        self.assertIn(b"v2", nf.BIN.read_bytes())
        self.assertFalse((nf.APP / "lib/libapp.so").exists())

    def test_refuses_other_archives(self):
        t = self.home / "x.tar.gz"
        make_tar(t, {"something-else": b"x"})
        with self.assertRaises(ValueError):
            nf.install_tar(t)
        bad = self.home / "bad.tar.gz"
        make_tar(bad, {"../../evil": b"x"}, root="")
        with self.assertRaises(ValueError):
            nf.install_tar(bad)
        self.assertFalse(nf.BIN.exists())

    def test_token_is_private(self):
        nf.save_token("  abc  \n")
        self.assertEqual(nf.token(), "abc")
        self.assertEqual(nf.TOKEN.stat().st_mode & 0o777, 0o600)

    def test_picks_newest_main_build_and_skips_same(self):
        releases = [
            {"tag_name": "desktop-9", "prerelease": True, "assets": [{"name": nf.ASSET, "url": "u9"}]},
            {"tag_name": "desktop-8", "prerelease": False, "assets": [{"name": nf.ASSET, "url": "u8"}]},
        ]

        class R(io.BytesIO):
            def __enter__(self):
                return self

            def __exit__(self, *a):
                return False

        with mock.patch.object(nf, "_api", lambda url, tok, accept=None: R(json.dumps(releases).encode())):
            self.assertEqual(nf.newest_release("t"), ("desktop-8", "u8"))
        nf.save_token("t")
        make_tar(self.home / "b.tar.gz", {"now-feed-plus": b"x"})
        nf.install_tar(self.home / "b.tar.gz", "desktop-8")
        with mock.patch.object(nf, "newest_release", lambda tok: ("desktop-8", "u8")):
            self.assertFalse(nf.update(force=True))  # already the newest
        # Checked within the day: no second look.
        with mock.patch.object(nf, "newest_release", side_effect=AssertionError("looked again")):
            self.assertFalse(nf.update())


if __name__ == "__main__":
    unittest.main()
