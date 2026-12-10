"""Adapt Flutter's generated Windows runner: the app's name, window title and size, and its icon.
Usage: python windows_setup.py <app folder>   (after `flutter create --platforms=windows`)"""
import re
import sys
from pathlib import Path

root = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
win = root / "windows"


def sub(path, pattern, repl, count=0):
    p = win / path
    s = p.read_text(encoding="utf-8")
    new, n = re.subn(pattern, repl, s, count=count)
    assert n, f"{path}: {pattern} not found"
    p.write_text(new, encoding="utf-8")


sub("CMakeLists.txt", r'set\(BINARY_NAME "[^"]*"\)', 'set(BINARY_NAME "TorrentSearchEngine")')
# Visual Studio 2026 refuses the old coroutine header the web view plugin still uses, unless this is set.
sub("CMakeLists.txt", r"(project\([^)]*\)\n)",
    r"\1add_compile_definitions(_SILENCE_EXPERIMENTAL_COROUTINE_DEPRECATION_WARNINGS)\n", count=1)
sub("runner/main.cpp", r'window\.Create\(L"[^"]*"', 'window.Create(L"Torrent Search Engine"')
sub("runner/main.cpp", r"Win32Window::Size size\(\d+, \d+\);", "Win32Window::Size size(1180, 760);")
for key in ("FileDescription", "ProductName", "InternalName"):
    sub("runner/Runner.rc", rf'VALUE "{key}", "[^"]*"', f'VALUE "{key}", "Torrent Search Engine"')
sub("runner/Runner.rc", r'VALUE "OriginalFilename", "[^"]*"', 'VALUE "OriginalFilename", "TorrentSearchEngine.exe"')

# The app icon, from the iPhone icon.
from PIL import Image  # noqa: E402

img = Image.open(root / "assets/icon.png").convert("RGBA")
img.save(win / "runner/resources/app_icon.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print("windows runner ready")
