#!/usr/bin/python3
"""CI: open GlassTube's sign-in window and photograph Google's page (it can't sign in: no account)"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "files/system/usr/share/gill-osaab/glasstube"))
import signin  # noqa: E402
import tube_core  # noqa: E402
from PySide6.QtCore import Qt, QTimer  # noqa: E402
from PySide6.QtWidgets import QApplication  # noqa: E402

out = sys.argv[1] if len(sys.argv) > 1 else "signin.png"
QApplication.setAttribute(Qt.AA_ShareOpenGLContexts)
app = QApplication([])
store = tube_core.Store("/tmp/gt-si/d", "/tmp/gt-si/c")
s = signin.SignIn(store)
s.open()
print("user agent:", s.profile.httpUserAgent())


def shot():
    s.win.grab().save(out)
    print("SIGNIN page:", s.view.url().toString(), "| title:", s.view.title())
    app.quit()


QTimer.singleShot(15000, shot)
app.exec()
