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

    def run_session(self, home, bindir, gamescope_rc=1):
        (bindir / "gamescope").write_text(f"#!/bin/sh\nexit {gamescope_rc}\n")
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
            (home / ".cache/gill-osaab/arrive").write_text("gill-osaab\n")
            self.run_session(home, bindir, 0)
            self.assertFalse((home / ".local/state/gill-osaab/gamemode-fails").exists())
            time.sleep(1)  # let the session's background jobs finish before the folder is removed


if __name__ == "__main__":
    unittest.main()
