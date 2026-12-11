"""GlassTube: the Qt side. The video plays through libmpv drawn into the Qt Quick scene (OpenGL);
tube_core does the finding, Store keeps settings and lists, the QML in qml/ is the look."""
import ctypes
import json
import locale
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

from PySide6.QtCore import (QObject, QStandardPaths, QTimer, QUrl, Property, Qt, Signal, Slot)
from PySide6.QtGui import QDesktopServices, QGuiApplication, QIcon
from PySide6.QtWidgets import QApplication
from PySide6.QtNetwork import QNetworkAccessManager, QNetworkDiskCache
from PySide6.QtQml import QQmlApplicationEngine, QQmlNetworkAccessManagerFactory, qmlRegisterType
from PySide6.QtQuick import QQuickFramebufferObject, QQuickWindow, QSGRendererInterface

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
# The Windows and Linux downloads (not Gill(OS), which has these as packages) carry libmpv, a
# JavaScript runtime for YouTube (deno) and ffmpeg inside the app: make them findable first.
if getattr(sys, "frozen", False):
    _BUNDLE = Path(getattr(sys, "_MEIPASS", HERE))
    os.environ["PATH"] = os.pathsep.join(
        [str(_BUNDLE), str(_BUNDLE / "tools"), str(_BUNDLE / "tools" / "bin"), os.environ.get("PATH", "")])
    if hasattr(os, "add_dll_directory"):
        os.add_dll_directory(str(_BUNDLE))
WINDOWS = sys.platform == "win32"
import tube_core  # noqa: E402
import signin  # noqa: E402  (Qt WebEngine has to be loaded before the app starts)

try:
    import mpv  # python-mpv (needs libmpv)
except (ImportError, OSError):
    mpv = None


# ---------------------------------------------------------------- the video surface

def _proc_address_fn():
    """libmpv asks for OpenGL functions by name: Qt's current context answers (EGL on Wayland, GLX on X11);
    the EGL loader is the fallback"""
    from PySide6.QtGui import QOpenGLContext
    egl = None
    try:
        egl = ctypes.CDLL("libEGL.so.1").eglGetProcAddress
        egl.restype, egl.argtypes = ctypes.c_void_p, [ctypes.c_char_p]
    except (OSError, AttributeError):
        pass

    def gpa(_ctx, name):
        c = QOpenGLContext.currentContext()
        addr = c.getProcAddress(name) if c is not None else 0
        if not addr and egl is not None:
            addr = egl(name)
        return int(addr or 0)
    return gpa


if mpv is not None:
    from PySide6.QtOpenGL import QOpenGLFramebufferObject, QOpenGLFramebufferObjectFormat

    class _Renderer(QQuickFramebufferObject.Renderer):
        def __init__(self, item):
            super().__init__()
            self.item = item
            self.ctx = None
            self._gpa = mpv.MpvGlGetProcAddressFn(_proc_address_fn())

        def createFramebufferObject(self, size):
            if self.ctx is None and self.item._player is not None and self.item._player.mpv is not None:
                self.ctx = mpv.MpvRenderContext(self.item._player.mpv, "opengl",
                                                opengl_init_params={"get_proc_address": self._gpa})
                self.ctx.update_cb = self.item.frameReady.emit
            fmt = QOpenGLFramebufferObjectFormat()
            fmt.setAttachment(QOpenGLFramebufferObject.CombinedDepthStencil)
            self._fbo = QOpenGLFramebufferObject(size, fmt)  # (kept: Python must not free it under Qt)
            return self._fbo

        def render(self):
            if self.ctx is None:
                return
            fbo = self.framebufferObject()
            self.ctx.render(flip_y=False, opengl_fbo={"w": fbo.width(), "h": fbo.height(), "fbo": fbo.handle()})
            try:
                from PySide6.QtQuick import QQuickOpenGLUtils
                QQuickOpenGLUtils.resetOpenGLState()
            except ImportError:
                pass

        def release(self):
            """free libmpv's drawing state while the OpenGL context still exists"""
            if self.ctx is not None:
                self.ctx.update_cb = None
                try:
                    self.ctx.free()
                except Exception:
                    pass
                self.ctx = None


class VideoSurface(QQuickFramebufferObject):
    """<VideoSurface { source: player }> in QML"""
    frameReady = Signal()
    playerChanged = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._player = None
        self.frameReady.connect(self.update)  # mpv calls from its own thread: queued to ours

    def createRenderer(self):
        if mpv is None:
            return None
        self._renderer = _Renderer(self)
        win = self.window()
        if win is not None:
            win.sceneGraphInvalidated.connect(self._renderer.release, Qt.DirectConnection)
        return self._renderer

    def _get_player(self):
        return self._player

    def _set_player(self, p):
        self._player = p
        self.playerChanged.emit()
        self.update()

    source = Property(QObject, _get_player, _set_player, notify=playerChanged)


# ---------------------------------------------------------------- the player

class Player(QObject):
    changed = Signal()            # position/duration/paused/buffering
    ended = Signal()
    skipped = Signal(str)          # SponsorBlock: "sponsor", "intro"...
    error = Signal(str)

    def __init__(self, store):
        super().__init__()
        self.store = store
        self._pos = 0.0
        self._dur = 0.0
        self._paused = True
        self._buffering = False
        self._cache = 0.0
        self._vid = ""
        self._segments = []
        self._last_save = 0
        self.mpv = None
        if mpv is None:
            return
        locale.setlocale(locale.LC_NUMERIC, "C")  # libmpv refuses to start otherwise
        s = store.settings()
        software = sys.platform.startswith("linux") and (
            not any(Path("/dev/dri").glob("renderD*")) if Path("/dev/dri").exists() else True)
        self.mpv = mpv.MPV(vo="libmpv", hwdec="auto-safe", ytdl=False, keep_open="yes", idle="yes",
                           cache="yes", demuxer_max_bytes="150MiB", demuxer_readahead_secs=30,
                           user_agent=tube_core.UA, audio_client_name="GlassTube",
                           sub_auto="no", volume_max=130, speed=float(s.get("speed", 1.0)),
                           ao=os.environ.get("GLASSTUBE_AO", "wasapi," if WINDOWS else "pipewire,pulse,alsa,"))
        if software:  # no GPU (a VM): the fancy scalers draw garbage on the software renderer
            for k in ("scale", "dscale", "cscale"):
                self.mpv[k] = "bilinear"
        for kv in filter(None, os.environ.get("GLASSTUBE_MPV", "").split(",")):  # tests/tuning: k=v,k=v
            k, _, v = kv.partition("=")
            self.mpv[k] = v
        self._tick = QTimer(self, interval=250, timeout=self._poll)
        self._tick.start()

        @self.mpv.event_callback("end-file")
        def _end(ev):
            try:
                reason = ev.data.reason
            except AttributeError:
                reason = None
            if reason == 0:  # EOF
                QTimer.singleShot(0, self.ended.emit)

    # mpv's properties read on a timer (fewer cross-thread signals than observers)
    def _poll(self):
        m = self.mpv
        try:
            pos = m.time_pos or 0.0
            dur = m.duration or self._dur
            paused = bool(m.pause)
            buf = bool(m.paused_for_cache) or (bool(m.seeking) and not paused)
            cache = (m.demuxer_cache_time or 0.0)
            idle = bool(m.idle_active)
        except Exception:
            return
        if idle:
            paused = True
        eof = bool(getattr(m, "eof_reached", False))
        if eof:
            paused = True
        if (pos, dur, paused, buf, cache) != (self._pos, self._dur, self._paused, self._buffering, self._cache):
            self._pos, self._dur, self._paused, self._buffering, self._cache = pos, dur, paused, buf, cache
            self.changed.emit()
        for seg in self._segments:  # SponsorBlock
            if seg["start"] <= pos < seg["end"] - 0.5 and not seg.get("done"):
                seg["done"] = True
                m.seek(seg["end"], "absolute")
                self.skipped.emit(seg.get("category", "sponsor"))
        if self._vid and time.time() - self._last_save > 10 and dur and not eof:
            self._last_save = time.time()
            self.store.set_position(self._vid, pos, dur)

    @Slot(str, str, str, "QVariant", float)
    def load(self, vid, video, audio, headers, start):
        if self.mpv is None:
            self.error.emit("The video player (libmpv) isn't installed")
            return
        self.save()
        self._vid, self._segments = vid, []
        hdr = ",".join(f"{k}: {v}" for k, v in (plain(headers) or {}).items()
                       if k.lower() not in ("user-agent",) and "," not in str(v))
        opts = {"start": str(max(0.0, start))}
        if audio:
            opts["audio-files-append"] = audio
        if hdr:
            opts["http-header-fields"] = hdr
        self._dur = 0.0
        # per-file options as "key=%len%value" so commas and colons in the URLs need no escaping
        optstr = ",".join(f"{k}=%{len(str(v).encode())}%{v}" for k, v in opts.items())
        try:
            self.mpv.command("loadfile", video, "replace", -1, optstr)
        except (TypeError, ValueError):  # libmpv before 0.38: no index argument
            self.mpv.command("loadfile", video, "replace", optstr)
        self.mpv.pause = False

    @Slot("QVariant")
    def setSegments(self, segs):
        self._segments = [dict(s) for s in (plain(segs) or [])]

    @Slot(str)
    def addCaptions(self, url):
        if self.mpv is not None and url:
            try:
                self.mpv.command("sub-add", url, "select")
            except Exception:
                pass

    @Slot(bool)
    def setCaptions(self, on):
        if self.mpv is not None:
            self.mpv.sub_visibility = on

    @Slot()
    def toggle(self):
        if self.mpv is not None:
            if self._dur and self._pos >= self._dur - 0.3:
                self.mpv.seek(0, "absolute")
            self.mpv.pause = not self.mpv.pause

    @Slot(bool)
    def setPaused(self, p):
        if self.mpv is not None:
            self.mpv.pause = p

    @Slot(float)
    def seek(self, sec):
        if self.mpv is not None:
            self.mpv.seek(max(0.0, sec), "absolute+keyframes" if abs(sec - self._pos) > 30 else "absolute")
            for seg in self._segments:  # going back over a skipped part lets it play
                if sec < seg["start"]:
                    seg["done"] = False

    @Slot(float)
    def seekBy(self, d):
        self.seek(self._pos + d)

    @Slot(float)
    def setSpeed(self, s):
        if self.mpv is not None:
            self.mpv.speed = s

    @Slot()
    def stop(self):
        self.save()
        self._vid = ""
        if self.mpv is not None:
            self.mpv.command("stop")

    @Slot()
    def save(self):
        if self._vid and self._dur:
            self.store.set_position(self._vid, self._pos, self._dur)

    position = Property(float, lambda s: s._pos, notify=changed)
    duration = Property(float, lambda s: s._dur, notify=changed)
    paused = Property(bool, lambda s: s._paused, notify=changed)
    buffering = Property(bool, lambda s: s._buffering, notify=changed)
    buffered = Property(float, lambda s: s._cache, notify=changed)
    available = Property(bool, lambda s: s.mpv is not None, constant=True)


# ---------------------------------------------------------------- the rest of the app

class Tube(QObject):
    reply = Signal(int, bool, "QVariant")
    settingsChanged = Signal()
    downloadsChanged = Signal()
    downloadProgress = Signal(str, float, str)   # id, percent, "2.1MiB/s · 0:42 left"
    downloadDone = Signal(str, bool, str)
    toast = Signal(str)

    def __init__(self, core):
        super().__init__()
        self.core = core
        self._n = 0
        self._active = {}

    def _run(self, fn, *args):
        self._n += 1
        rid = self._n

        def work():
            try:
                out = fn(*args)
                ok = True
            except Exception as e:
                out, ok = friendly(e), False
            self.reply.emit(rid, ok, out)
        threading.Thread(target=work, daemon=True).start()
        return rid

    @Slot(str, "QVariant", result=int)
    def call(self, method, args):
        """call('search', ['cats']) -> id; the answer arrives as reply(id, ok, data)"""
        fn = {
            "home": self.core.home, "search": self.core.search, "video": self.core.video,
            "related": self.core.related, "channel": self.core.channel, "comments": self.core.comments,
            "dislikes": self.core.dislikes, "segments": self.core.sponsor_segments,
            "streams": self.core.streams, "subscriptions": self.core.subscriptions_feed,
            "downloads": self.core.downloads, "import_subscriptions": self.core.import_subscriptions,
            "import_takeout": lambda p: self.core.import_takeout(QUrl(p).toLocalFile() if p.startswith("file:") else p),
        }.get(method)
        if fn is None:
            return -1
        return self._run(fn, *(plain(args) or []))

    # ---- settings and lists (quick, from files)
    @Property("QVariant", notify=settingsChanged)
    def settings(self):
        return self.core.store.settings()

    @Slot(str, "QVariant")
    def setSetting(self, key, value):
        value = plain(value)
        self.core.store.set_setting(key, value)
        self.settingsChanged.emit()

    @Slot(result="QVariant")
    def subscriptions(self):
        return self.core.store.subscriptions()

    @Slot(str, str, str, result=bool)
    def toggleSubscribe(self, cid, name, avatar):
        if self.core.store.subscribed(cid):
            self.core.store.unsubscribe(cid)
            return False
        self.core.store.subscribe(cid, name, avatar)
        return True

    @Slot(result="QVariant")
    def history(self):
        return self.core.store.history()

    @Slot("QVariant")
    def addHistory(self, v):
        self.core.store.add_history(dict(plain(v)))

    @Slot()
    def clearHistory(self):
        self.core.store.clear_history()

    @Slot(result="QVariant")
    def watchLater(self):
        return self.core.store.watch_later()

    @Slot("QVariant", result=bool)
    def toggleWatchLater(self, v):
        return self.core.store.toggle_watch_later(dict(plain(v)))

    @Slot(result="QVariant")
    def positions(self):
        return self.core.store.positions()

    @Slot(result=str)
    def ytdlpVersion(self):
        return self.core.yt.version()

    @Property("QVariant", constant=True)
    def topics(self):
        return tube_core.TOPICS

    # ---- helpers for the page
    @Slot(str)
    def copy(self, text):
        QGuiApplication.clipboard().setText(text)
        self.toast.emit("Link copied")

    @Slot(str)
    def openUrl(self, url):
        if not sys.platform.startswith("linux"):  # Windows: the default browser / Explorer
            QDesktopServices.openUrl(QUrl(url))
            return
        subprocess.Popen(["xdg-open", url], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    @Slot(str)
    def openFile(self, path):
        self.openUrl(QUrl.fromLocalFile(path).toString())

    @Slot(str)
    def showInFolder(self, path):
        self.openUrl(QUrl.fromLocalFile(str(Path(path).parent)).toString())

    @Slot(str)
    def deleteDownload(self, path):
        try:
            Path(path).unlink()
        except OSError:
            pass
        self.downloadsChanged.emit()

    @Slot(float, result=float)
    def brightness(self, delta):
        """screen brightness, 0..1; delta changes it (the left side of the video)"""
        return screen.change(delta)

    @Slot(float, result=float)
    def volume(self, delta):
        return speaker.change(delta)

    # ---- YouTube account: sign in with Google inside GlassTube
    accountChanged = Signal()

    @Property(bool, notify=accountChanged)
    def signedIn(self):
        return self.core.store.signed_in()

    @Property(bool, constant=True)
    def canSignIn(self):
        return signin.AVAILABLE

    @Slot()
    def signIn(self):
        self.signin.open()

    @Slot()
    def signOut(self):
        self.signin.sign_out()

    def _signed(self, ok, msg):
        self.accountChanged.emit()
        self.toast.emit(msg)
        if ok:  # bring in your subscriptions straight away
            self.core.store.set_setting("subs_synced", 0)
            threading.Thread(target=self.core.sync_subscriptions, daemon=True).start()

    # ---- downloads
    @Slot(str, str, str, int)
    def download(self, vid, title, kind, quality):
        key = f"{vid}:{kind}"
        if key in self._active:
            return
        self._active[key] = True
        name = title[:80]
        what = "audio" if kind == "audio" else "video"
        # one notification that updates in place: downloading 0…100 %, then done (clear it like on iPhone)
        notes.show(key, f"Downloading {what}", name, pct=0)
        self.toast.emit("Downloading… (see Notifications)")
        last = [0.0, 0]

        def progress(pct, speed, eta):
            if time.time() - last[0] < 0.4:
                return
            last[0] = time.time()
            detail = " · ".join(x for x in (speed, f"{eta} left" if eta and eta != "Unknown" else "") if x)
            self.downloadProgress.emit(vid, pct, detail)
            if int(pct) // 10 > last[1]:  # every 10 %
                last[1] = int(pct) // 10
                notes.show(key, f"Downloading {what} · {int(pct)}%", name + (f"\n{detail}" if detail else ""), pct=pct)

        def done(ok, msg):
            self._active.pop(key, None)
            self.downloadDone.emit(vid, ok, msg)
            self.downloadsChanged.emit()
            if ok:
                notes.show(key, f"Downloaded {what}", f"{name}\nSaved in {Path(msg).parent}", finished=True)
            else:
                notes.show(key, "Download failed", f"{name}\n{msg}", finished=True)

        threading.Thread(target=self.core.download, args=(vid, title, kind, quality, progress, done),
                         daemon=True).start()

    @Slot(result="QVariant")
    def activeDownloads(self):
        return list(self._active)


def plain(v):
    """a value from QML as plain Python (some PySide versions hand over JS arrays/objects as QJSValue)"""
    return v.toVariant() if hasattr(v, "toVariant") else v


def friendly(e):
    msg = str(e).splitlines()[0] if str(e) else e.__class__.__name__
    if "Sign in to confirm" in msg or "not a bot" in msg:
        return ("YouTube wants you signed in from this network: Settings › YouTube account › Sign in with Google.")
    if "Private video" in msg:
        return "This video is private."
    if "unavailable" in msg.lower():
        return "This video isn't available."
    if "urlopen" in msg or "Network" in msg or "timed out" in msg:
        return "No connection. Check the internet and try again."
    return msg.replace("ERROR: ", "").replace("[youtube] ", "")[:240]


class Notifier:
    """desktop notifications (they collect in the notification list, cleared one by one or all at once);
    a download is one notification that updates in place"""

    def __init__(self):
        self.ids = {}
        self.exe = shutil.which("notify-send")

    def show(self, key, title, body, pct=None, finished=False):
        if not self.exe:
            return
        args = [self.exe, "-a", "GlassTube", "-i", "glasstube", "--print-id"]
        if key in self.ids:
            args += ["--replace-id", self.ids[key]]
        if pct is not None:  # progress bar where the desktop draws one; no sound or banner for each step
            args += ["-u", "low", "-h", f"int:value:{int(pct)}", "-h", "boolean:transient:false"]
        args += [title, body]
        try:
            out = subprocess.run(args, capture_output=True, text=True, timeout=5).stdout.strip()
        except (OSError, subprocess.SubprocessError):
            return
        if finished:
            self.ids.pop(key, None)
        elif out.isdigit():
            self.ids[key] = out


notes = Notifier()


def notify(title, body):
    notes.show(None, title, body, finished=True)


class _Level:
    """screen brightness (brightnessctl) or speaker volume (wpctl), changed by swipes without waiting
    for the tools: the level is tracked here and the newest value is sent when the last one finished"""

    def __init__(self, read, write):
        self.read, self.write = read, write
        self.level = None
        self.busy = None
        self.want = None

    def change(self, delta):
        if self.level is None:
            try:
                self.level = self.read()
            except Exception:
                self.level = 0.5
        self.level = min(1.0, max(0.0, self.level + delta))
        self.want = self.level
        if self.busy is None or self.busy.poll() is not None:
            self._send()
        return self.level

    def _send(self):
        if self.want is None:
            return
        try:
            self.busy = self.write(self.want)
        except OSError:
            self.busy = None
        self.want = None


def _bright_read():
    out = subprocess.run(["brightnessctl", "-m", "info"], capture_output=True, text=True, timeout=2).stdout
    # "intel_backlight,backlight,512,53%,960"
    return int(out.split(",")[3].rstrip("%")) / 100


def _bright_write(v):
    return subprocess.Popen(["brightnessctl", "-q", "set", f"{max(1, round(v * 100))}%"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def _vol_read():
    out = subprocess.run(["wpctl", "get-volume", "@DEFAULT_AUDIO_SINK@"], capture_output=True, text=True,
                         timeout=2).stdout  # "Volume: 0.45"
    return float(out.split()[1])


def _vol_write(v):
    return subprocess.Popen(["wpctl", "set-volume", "@DEFAULT_AUDIO_SINK@", f"{v:.2f}"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


screen = _Level(_bright_read, _bright_write)
speaker = _Level(_vol_read, _vol_write)


class CachedNam(QQmlNetworkAccessManagerFactory):
    """thumbnails kept on disk, so scrolling back and opening the app again is instant"""

    def create(self, parent):
        nam = QNetworkAccessManager(parent)
        cache = QNetworkDiskCache(nam)
        cache.setCacheDirectory(str(Path(QStandardPaths.writableLocation(
            QStandardPaths.CacheLocation) or "/tmp/glasstube") / "thumbs"))
        cache.setMaximumCacheSize(300 * 1024 * 1024)
        nam.setCache(cache)
        return nam


TOUR = [  # (wait ms, step, argument, screenshot name)
    (2500, "", "", "home"), (300, "go", "explore", ""), (1500, "", "", "explore"),
    (300, "go", "settings", ""), (900, "", "", "settings"), (300, "play", "fakevideo03", ""),
    (4500, "", "", "watch"), (300, "menu", "", ""), (700, "", "", "watch-menu"), (300, "closemenu", "", ""),
    (300, "gesture", "bright", ""), (250, "", "", "watch-brightness"), (300, "fullscreen", "1", ""),
    (1800, "", "", "fullscreen"), (300, "fullscreen", "0", ""), (600, "back", "", ""), (1200, "", "", "mini"),
    (300, "theme", "light", ""), (300, "go", "home", ""), (1500, "", "", "home-light"),
    (300, "go", "downloads", ""), (900, "", "", "downloads"), (300, "theme", "dark", ""), (300, "quit", "", "")]


def tour(root, folder, app):
    Path(folder).mkdir(parents=True, exist_ok=True)
    from PySide6.QtCore import QMetaObject, Q_ARG, Qt
    t = 0
    for wait, step, arg, shot in TOUR:
        t += wait

        def run(step=step, arg=arg, shot=shot):
            if step == "quit":
                app.quit()
                return
            if step:
                QMetaObject.invokeMethod(root, "testStep", Qt.DirectConnection, Q_ARG("QVariant", step),
                                         Q_ARG("QVariant", arg))
            if shot:
                root.grabWindow().save(str(Path(folder) / f"{shot}.png"))
                print(f"SHOT {shot}", flush=True)
        QTimer.singleShot(t, run)


def main(argv=None):
    argv = argv if argv is not None else sys.argv
    os.environ.setdefault("QT_QUICK_CONTROLS_STYLE", "Basic")
    # draw on the main thread: libmpv calls back into Python while drawing, and with Qt's render thread
    # that could wait on Python's lock held by the main thread (a freeze)
    os.environ.setdefault("QSG_RENDER_LOOP", "basic")
    QQuickWindow.setGraphicsApi(QSGRendererInterface.GraphicsApi.OpenGL)  # libmpv draws with OpenGL
    QGuiApplication.setDesktopFileName("glasstube")
    QApplication.setAttribute(Qt.AA_ShareOpenGLContexts)  # the sign-in browser and the video share OpenGL
    app = QApplication(argv)
    app.setApplicationName("GlassTube")
    app.setOrganizationName("gill-osaab")
    app.setWindowIcon(QIcon.fromTheme("glasstube", QIcon(str(HERE / "glasstube.svg"))))

    store = tube_core.Store()
    core = tube_core.Tube(store)
    fake = os.environ.get("GLASSTUBE_FAKE")  # tests: made-up videos, no network
    if fake:
        import importlib.util
        spec = importlib.util.spec_from_file_location("glasstube_fake", fake)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        mod.install(core, os.environ.get("GLASSTUBE_FAKE_DIR", "/tmp/glasstube-fake"))
    else:
        if store.settings().get("update_engine", True):
            threading.Thread(target=core.yt.update, daemon=True).start()  # a fresh yt-dlp for next time
        # signed in through a browser: channels you subscribed to on YouTube since yesterday come in too
        threading.Thread(target=core.sync_subscriptions, daemon=True).start()
    player = Player(store)
    tube = Tube(core)
    tube.signin = signin.SignIn(store, tube)
    tube.signin.done.connect(tube._signed)

    qmlRegisterType(VideoSurface, "GlassTube", 1, 0, "VideoSurface")
    engine = QQmlApplicationEngine()
    factory = CachedNam()
    engine.setNetworkAccessManagerFactory(factory)
    ctx = engine.rootContext()
    ctx.setContextProperty("tube", tube)
    ctx.setContextProperty("player", player)
    ctx.setContextProperty("startArg", next((a for a in argv[1:] if not a.startswith("-")), ""))
    engine.load(QUrl.fromLocalFile(str(HERE / "qml" / "Main.qml")))
    if not engine.rootObjects():
        return 1
    if os.environ.get("GLASSTUBE_SHOTS"):  # tests: walk through the pages taking screenshots
        tour(engine.rootObjects()[0], os.environ["GLASSTUBE_SHOTS"], app)
    elif os.environ.get("GLASSTUBE_SMOKE"):  # tests: open, draw a few frames, quit
        QTimer.singleShot(int(os.environ["GLASSTUBE_SMOKE"]), app.quit)
    code = app.exec()
    player.stop()
    for w in engine.rootObjects():
        w.close()
    del engine  # the page (and libmpv's drawing state) goes before the player it uses
    if player.mpv is not None:
        player.mpv.terminate()
    return code


if __name__ == "__main__":
    sys.exit(main())
