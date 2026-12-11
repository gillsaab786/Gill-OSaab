"""Sign in to YouTube with Google, in a small browser window inside GlassTube.

Google's own page does the sign-in (password, 2-step, passkeys); GlassTube never sees the password.
When youtube.com shows you signed in, its cookies are saved for yt-dlp (youtube-cookies.txt, only
readable by you) and the window closes. The browser's data stays in GlassTube's folder, so signing in
again later is usually one tap.
"""
from PySide6.QtCore import QObject, Qt, QUrl, Signal
from PySide6.QtWidgets import QHBoxLayout, QLabel, QPushButton, QVBoxLayout, QWidget

try:
    from PySide6.QtWebEngineCore import QWebEnginePage, QWebEngineProfile
    from PySide6.QtWebEngineWidgets import QWebEngineView
    AVAILABLE = True
except ImportError:  # Qt WebEngine not installed
    AVAILABLE = False

START = "https://accounts.google.com/ServiceLogin?service=youtube&continue=https%3A%2F%2Fwww.youtube.com%2F"
KEEP = ("youtube.com", "google.com")                 # the cookies yt-dlp needs
SIGNED_IN = {"LOGIN_INFO", "SAPISID", "__Secure-3PAPISID"}  # youtube.com has these once you're signed in


def chrome_agent(agent):
    """the browser's own user agent without the 'QtWebEngine/x' part (Google turns embedded browsers away)"""
    return " ".join(p for p in agent.split() if not p.startswith("QtWebEngine/"))


def cookie_dict(c):
    exp = c.expirationDate()
    return {
        "domain": c.domain(), "name": bytes(c.name()).decode("utf-8", "replace"),
        "value": bytes(c.value()).decode("utf-8", "replace"), "path": c.path() or "/",
        "secure": c.isSecure(), "expires": exp.toSecsSinceEpoch() if exp.isValid() else 0,
    }


class SignIn(QObject):
    done = Signal(bool, str)   # signed in?, message

    def __init__(self, store, parent=None):
        super().__init__(parent)
        self.store = store
        self.win = None
        self.profile = None
        self.cookies = {}

    def _profile(self):
        if self.profile is None:
            folder = self.store.data / "browser"
            folder.mkdir(parents=True, exist_ok=True)
            self.profile = QWebEngineProfile("glasstube", self)
            self.profile.setPersistentStoragePath(str(folder / "storage"))
            self.profile.setCachePath(str(folder / "cache"))
            self.profile.setPersistentCookiesPolicy(QWebEngineProfile.PersistentCookiesPolicy.ForcePersistentCookies)
            self.profile.setHttpUserAgent(chrome_agent(self.profile.httpUserAgent()))
            store = self.profile.cookieStore()
            store.cookieAdded.connect(self._added)
            store.cookieRemoved.connect(self._removed)
            store.loadAllCookies()
        return self.profile

    def _key(self, c):
        return (c.domain(), bytes(c.name()), c.path())

    def _added(self, c):
        if c.domain().lstrip(".").endswith(KEEP):
            self.cookies[self._key(c)] = cookie_dict(c)

    def _removed(self, c):
        self.cookies.pop(self._key(c), None)

    def signed_in(self):
        return any(v["domain"].lstrip(".").endswith("youtube.com") and v["name"] in SIGNED_IN
                   for v in self.cookies.values())

    def open(self):
        if not AVAILABLE:
            self.done.emit(False, "The sign-in window needs Qt WebEngine, which isn't installed")
            return
        if self.win is not None:
            self.win.raise_()
            self.win.activateWindow()
            return
        w = QWidget()
        w.setWindowTitle("Sign in to YouTube – GlassTube")
        w.resize(520, 720)
        w.setAttribute(Qt.WA_DeleteOnClose)
        top = QHBoxLayout()
        top.setContentsMargins(14, 10, 10, 10)
        label = QLabel("Sign in with your Google account. GlassTube never sees your password.")
        label.setWordWrap(True)
        cancel = QPushButton("Cancel")
        cancel.clicked.connect(w.close)
        top.addWidget(label, 1)
        top.addWidget(cancel)
        view = QWebEngineView()
        view.setPage(QWebEnginePage(self._profile(), view))
        view.page().urlChanged.connect(self._check)
        view.page().loadFinished.connect(lambda _ok: self._check(view.url()))
        box = QVBoxLayout(w)
        box.setContentsMargins(0, 0, 0, 0)
        box.setSpacing(0)
        box.addLayout(top)
        box.addWidget(view, 1)
        w.destroyed.connect(self._closed)
        self.win, self.view = w, view
        view.load(QUrl(START))
        w.show()

    def _check(self, url):
        if self.win is None or not url.host().endswith("youtube.com") or not self.signed_in():
            return
        self.store.save_cookies(list(self.cookies.values()))
        self.done.emit(True, "Signed in to YouTube")
        w, self.win = self.win, None
        w.close()

    def _closed(self):
        self.win = None

    def sign_out(self):
        self.store.sign_out()
        if AVAILABLE:
            self._profile().cookieStore().deleteAllCookies()
        self.cookies.clear()
        self.done.emit(False, "Signed out")
