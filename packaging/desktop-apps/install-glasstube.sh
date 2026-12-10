#!/bin/sh
# Installs GlassTube from this folder for you (or for everyone, run as root), with an apps-menu entry.
# Gill(OS) already has GlassTube built in: this is for other Linux systems.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
if [ "$(id -u)" = 0 ]; then
  DEST=/opt/glasstube; BIN=/usr/local/bin; APPS=/usr/share/applications; ICONS=/usr/share/icons/hicolor/512x512/apps
else
  DEST=$HOME/.local/share/glasstube-app; BIN=$HOME/.local/bin; APPS=$HOME/.local/share/applications
  ICONS=$HOME/.local/share/icons/hicolor/512x512/apps
fi
rm -rf "$DEST"; mkdir -p "$DEST" "$BIN" "$APPS" "$ICONS"
cp -a "$HERE/." "$DEST/"
ln -sf "$DEST/GlassTube" "$BIN/glasstube-app"
cp "$HERE/glasstube.png" "$ICONS/glasstube.png"
cat > "$APPS/glasstube-app.desktop" <<EOD
[Desktop Entry]
Type=Application
Name=GlassTube
Comment=Watch and download YouTube videos, without ads
Exec=$DEST/GlassTube %u
Icon=glasstube
Terminal=false
Categories=AudioVideo;Video;Player;Network;
StartupWMClass=glasstube
EOD
echo "GlassTube installed: open it from your apps menu (or run glasstube-app)."
if ! ldconfig -p 2>/dev/null | grep -q 'libmpv\.so'; then
  echo
  echo "One more thing: GlassTube plays videos with mpv's library, which isn't installed yet:"
  echo "  Ubuntu / Debian / Mint:  sudo apt install libmpv2   (older: libmpv1)"
  echo "  Fedora:                  sudo dnf install mpv-libs"
  echo "  Arch:                    sudo pacman -S mpv"
fi
if ! command -v ffmpeg >/dev/null; then
  echo "  For downloads in the best quality, also install ffmpeg (sudo apt install ffmpeg / sudo dnf install ffmpeg-free)."
fi
if ! ldconfig -p 2>/dev/null | grep -q 'libxcb-cursor\.so'; then
  echo "  (If it doesn't open on an X11 desktop: sudo apt install libxcb-cursor0, or your system's libxcb-cursor.)"
fi
