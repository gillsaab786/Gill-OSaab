import os
import time
import subprocess
import tempfile
import unittest
from pathlib import Path

from helpers import ROOT

SCRIPT = ROOT / "files/core-system/usr/libexec/gill-osaab/gosaab-gamemode-session"


class GameModeFallback(unittest.TestCase):
    """Game Mode that dies right away 3 times in a row: the PC starts in the desktop instead."""

    def run_session(self, home, bindir, gamescope_rc=1, during=""):
        (bindir / "gamescope").write_text(f"#!/bin/sh\n{during}\nexit {gamescope_rc}\n")
        (bindir / "gamescope").chmod(0o755)
        env = {"HOME": str(home), "USER": "gill", "PATH": f"{bindir}:/usr/bin:/bin"}
        return subprocess.run(["sh", str(SCRIPT)], env=env, capture_output=True, text=True, timeout=30)

    def test_three_quick_failures_switch_to_desktop(self):
        with tempfile.TemporaryDirectory() as d:
            home, bindir = Path(d, "home"), Path(d, "bin")
            home.mkdir()
            bindir.mkdir()
            log = Path(d, "pkexec.log")
            for name, body in {"pkexec": f'echo "$@" >> {log}', "gosaab-fps": "", "gosaab-gpu": "",
                               "systemctl": "echo running", "pw-play": "",
                               "sleep": ""}.items():
                (bindir / name).write_text(f"#!/bin/sh\n{body}\nexit 0\n")
                (bindir / name).chmod(0o755)
            for i in range(2):
                self.run_session(home, bindir)
            fallback = home / ".cache/gill-osaab/gamemode-fallback"
            self.assertFalse(fallback.exists())
            self.assertNotIn("--boot", log.read_text() if log.exists() else "")
            self.run_session(home, bindir)
            self.assertTrue(fallback.exists())
            self.assertIn("--boot gill desktop", log.read_text())
            started = (home / ".local/state/gill-osaab/gamemode-start.log").read_text()
            self.assertEqual(started.count("Game Mode failed to start"), 3)
            # switching to the desktop on purpose is not a failure
            arrive = home / ".cache/gill-osaab/arrive"
            self.run_session(home, bindir, 0, during=f"echo gill-osaab > {arrive}")  # Steam's "Switch to Desktop"
            self.assertFalse((home / ".local/state/gill-osaab/gamemode-fails").exists())
            time.sleep(1)  # let the session's background jobs finish before the folder is removed


class SteamLoop(unittest.TestCase):
    """Steam restarts itself after updates: Game Mode must survive that, but not loop forever."""
    LOOP = ROOT / "files/core-system/usr/libexec/gill-osaab/gosaab-steam-loop"

    def run_loop(self, home, bindir):
        env = {"HOME": str(home), "PATH": f"{bindir}:/usr/bin:/bin"}
        return subprocess.run(["sh", str(self.LOOP)], env=env, capture_output=True, text=True, timeout=60)

    def setUp(self):
        self.d = tempfile.TemporaryDirectory()
        self.home, self.bin = Path(self.d.name, "home"), Path(self.d.name, "bin")
        self.home.mkdir()
        self.bin.mkdir()
        for name, body in {"systemctl": "echo running", "sleep": ""}.items():
            (self.bin / name).write_text(f"#!/bin/sh\n{body}\nexit 0\n")
            (self.bin / name).chmod(0o755)
        self.count = Path(self.d.name, "count")

    def tearDown(self):
        self.d.cleanup()

    def steam(self, body):
        (self.bin / "steam").write_text(f"#!/bin/sh\necho x >> {self.count}\n{body}\n")
        (self.bin / "steam").chmod(0o755)

    def test_restarts_steam_then_gives_up_if_it_keeps_dying(self):
        self.steam("exit 0")
        r = self.run_loop(self.home, self.bin)
        self.assertEqual(r.returncode, 1)
        self.assertEqual(self.count.read_text().count("x"), 5)

    def test_switch_to_desktop_ends_game_mode(self):
        cache = self.home / ".cache/gill-osaab"
        cache.mkdir(parents=True)
        self.steam(f"echo gill-osaab > {cache}/arrive; exit 0")
        r = self.run_loop(self.home, self.bin)
        self.assertEqual(r.returncode, 0)
        self.assertEqual(self.count.read_text().count("x"), 1)


if __name__ == "__main__":
    unittest.main()
