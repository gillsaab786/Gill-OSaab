"""GlassTube's icon (SVG) as PNG and Windows ICO. Usage: python make_icon.py <svg> <out folder>"""
import sys
from pathlib import Path

from PIL import Image
from PySide6.QtCore import Qt
from PySide6.QtGui import QGuiApplication, QImage, QPainter
from PySide6.QtSvg import QSvgRenderer

app = QGuiApplication(["x", "-platform", "offscreen"])
svg, out = QSvgRenderer(sys.argv[1]), Path(sys.argv[2])
img = QImage(512, 512, QImage.Format_ARGB32)
img.fill(Qt.transparent)
p = QPainter(img)
svg.render(p)
p.end()
out.mkdir(parents=True, exist_ok=True)
img.save(str(out / "glasstube.png"))
Image.open(out / "glasstube.png").save(out / "glasstube.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
print("icon ready")
