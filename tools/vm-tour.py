#!/usr/bin/env python3
"""Drive a booted Gill(OS) VM through QEMU's QMP socket: keys, typing, pointer, screenshots.

  vm-tour.py QMP_SOCKET OUT_DIR

Takes a tour of the desktop (Launchpad, Control Centre, recent apps, Spotlight, Settings pages, the
lock screen...) with a screenshot at each stop, and writes what the system says about itself (failed
services, sound, apps) to the journal with "AUDIT" in front, which the serial console carries out.
"""
import json
import socket
import sys
import time
from pathlib import Path

W, H = 1920, 1200  # the VM's screen (virtio-vga xres/yres)


class QMP:
    def __init__(self, path):
        for _ in range(60):
            try:
                self.s = socket.socket(socket.AF_UNIX)
                self.s.connect(path)
                break
            except OSError:
                time.sleep(1)
        self.f = self.s.makefile("rw")
        self.f.readline()  # greeting
        self.cmd("qmp_capabilities")

    def cmd(self, name, **args):
        self.f.write(json.dumps({"execute": name, "arguments": args} if args else {"execute": name}) + "\n")
        self.f.flush()
        while True:
            reply = json.loads(self.f.readline())
            if "return" in reply or "error" in reply:
                if "error" in reply:
                    print("qmp:", name, reply["error"], flush=True)
                return reply

    def shot(self, out, name):
        path = str(Path(out) / f"{name}.png")
        self.cmd("screendump", filename=path, format="png")
        print("shot", name, flush=True)

    def keys(self, *names, hold=80):
        self.cmd("send-key", keys=[{"type": "qcode", "data": n} for n in names], **{"hold-time": hold})
        time.sleep(0.25)

    def type(self, text):
        shifted = {"!": "1", "@": "2", "#": "3", "$": "4", "%": "5", "^": "6", "&": "7", "*": "8", "(": "9",
                   ")": "0", "_": "minus", "+": "equal", "{": "bracket_left", "}": "bracket_right",
                   "|": "backslash", ":": "semicolon", '"': "apostrophe", "<": "comma", ">": "dot", "?": "slash",
                   "~": "grave_accent"}
        plain = {" ": "spc", "-": "minus", "=": "equal", "[": "bracket_left", "]": "bracket_right",
                 "\\": "backslash", ";": "semicolon", "'": "apostrophe", ",": "comma", ".": "dot", "/": "slash",
                 "`": "grave_accent", "\n": "ret"}
        for ch in text:
            if ch.isalpha() and ch.isupper():
                self.keys("shift", ch.lower(), hold=30)
            elif ch.isalnum():
                self.keys(ch, hold=30)
            elif ch in shifted:
                self.keys("shift", shifted[ch], hold=30)
            elif ch in plain:
                self.keys(plain[ch], hold=30)

    def nudge(self):
        """move the pointer a little: the desktop isn't idle (it locks after 5 minutes otherwise)"""
        import random
        ev = lambda t, d: {"type": t, "data": d}
        x, y = random.randint(900, 1000), random.randint(560, 640)
        self.cmd("input-send-event", events=[ev("abs", {"axis": "x", "value": int(x * 32767 / W)}),
                                             ev("abs", {"axis": "y", "value": int(y * 32767 / H)})])

    def wait(self, seconds):
        end = time.time() + seconds
        while time.time() < end:
            time.sleep(min(20, max(0, end - time.time())))
            self.nudge()

    def click(self, x, y, button="left"):
        ax, ay = int(x * 32767 / W), int(y * 32767 / H)
        ev = lambda t, d: {"type": t, "data": d}
        self.cmd("input-send-event", events=[ev("abs", {"axis": "x", "value": ax}), ev("abs", {"axis": "y", "value": ay})])
        time.sleep(0.15)
        self.cmd("input-send-event", events=[ev("btn", {"down": True, "button": button})])
        time.sleep(0.08)
        self.cmd("input-send-event", events=[ev("btn", {"down": False, "button": button})])
        time.sleep(0.3)


def main():
    q = QMP(sys.argv[1])
    out = sys.argv[2]
    Path(out).mkdir(parents=True, exist_ok=True)
    # boot: a picture every 30 s for 4 minutes (boot splash, login screen, desktop)
    for i in range(8):
        time.sleep(30)
        q.shot(out, f"00-boot-{i}")
    # the test account's password, in case the login screen is up (harmless on the desktop)
    q.type("gill\n")
    time.sleep(45)
    q.shot(out, "01-desktop")
    tour = [
        ("02-launchpad", ("meta_l", "g"), ("meta_l", "g")),
        ("03-control-centre", ("meta_l", "a"), ("meta_l", "a")),
        ("04-notifications", ("meta_l", "n"), ("meta_l", "n")),
        ("05-spotlight", ("meta_l", "spc"), ("esc",)),
    ]
    for name, open_keys, close_keys in tour:
        q.keys(*open_keys)
        time.sleep(2.5)
        q.shot(out, name)
        q.keys(*close_keys)
        time.sleep(1.5)
    # a terminal: what the system says about itself goes to the journal (and out through the serial port)
    q.keys("meta_l", "ret")
    time.sleep(5)
    for line in [
        "logger -p user.err \"AUDIT failed units: $(systemctl --failed --no-legend --plain | awk '{print $1}' | tr '\\n' ' ')\"",
        "logger -p user.err \"AUDIT failed user units: $(systemctl --user --failed --no-legend --plain | awk '{print $1}' | tr '\\n' ' ')\"",
        "logger -p user.err \"AUDIT sound: $(wpctl status 2>&1 | sed -n '/Sinks:/,/Sources:/p' | tr -s ' \\n' ' ')\"",
        "logger -p user.err \"AUDIT apps: $(flatpak list --app --columns=application 2>&1 | tr '\\n' ' ')\"",
        "logger -p user.err \"AUDIT problems: $(gosaab-diagnose --json 2>/dev/null | tr -d '\\n' | head -c 2500)\"",
        "logger -p user.err \"AUDIT activity: $(cat ~/.cache/gill-osaab/activity.json 2>/dev/null | tr -d '\\n' | head -c 800)\"",
        "clear; systemctl --failed --no-pager; wpctl status | head -30",
    ]:
        q.type(line + "\n")
        time.sleep(1.5)
    time.sleep(3)
    q.shot(out, "06-terminal")
    # Settings, page by page: a loop in the terminal opens each page for 14 s (the terminal gets the focus
    # back in between); a picture of each
    pages = ["wifi", "appearance", "wallpaper", "display", "notifications", "lock", "privacy", "keyboard",
             "buttons", "game", "apps", "battery", "update", "problems", "about"]
    step = 26  # Settings may take a while to start in a VM without a GPU; how long goes to the journal
    q.type("clear; (for p in " + " ".join(pages) + "; do gosaab-settings $p 2>&1 | logger -t AUDIT-settings -p user.err & "
           f"sleep {step - 2}; pkill -f bin/gosaab-settings; sleep 2; done) &\n")
    t0 = time.time()
    for i, page in enumerate(pages):
        wait = t0 + i * step + step - 4 - time.time()
        if wait > 0:
            q.wait(wait)
        q.shot(out, f"07-settings-{i:02d}-{page}")
    q.wait(max(0, t0 + len(pages) * step + 2 - time.time()))
    # GlassTube: opens, the home feed loads (trending), a search
    q.type("clear; glasstube 2>&1 | logger -t AUDIT-glasstube -p user.err &\n")
    q.wait(25)
    q.shot(out, "07b-glasstube-home")
    q.keys("ctrl", "f")
    time.sleep(1)
    q.type("nasa\n")
    q.wait(15)
    q.shot(out, "07c-glasstube-search")
    q.keys("meta_l", "q")
    time.sleep(3)
    # windows: open two apps, recent apps, minimise into the Dock, full screen
    q.type("foot -T Second & nautilus & \n")
    time.sleep(6)
    q.shot(out, "08-apps-open")
    q.keys("meta_l", "up")
    time.sleep(2)
    q.shot(out, "09-recent-apps")
    q.keys("esc")
    time.sleep(1.5)
    q.keys("meta_l", "m")
    time.sleep(2)
    q.shot(out, "10-minimised-into-dock")
    q.keys("meta_l", "ctrl", "f")
    time.sleep(2)
    q.shot(out, "11-full-screen")
    q.keys("esc")
    time.sleep(1.5)
    q.click(W - 30, H - 30)  # the bottom right corner (Activity ring, if anything is installing)
    time.sleep(2)
    q.shot(out, "12-corner")
    q.keys("esc")
    # lock screen and back
    q.keys("meta_l", "l")
    time.sleep(3)
    q.shot(out, "13-lock-screen")
    q.type("gill\n")
    time.sleep(4)
    q.shot(out, "14-unlocked")
    print("tour done", flush=True)


if __name__ == "__main__":
    main()
