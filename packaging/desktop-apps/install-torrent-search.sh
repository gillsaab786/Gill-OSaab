#!/bin/sh
# Installs Torrent Search Engine from this folder for you (or for everyone, run as root), with an
# apps-menu entry. Gill(OS) Core has it built in.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
if [ "$(id -u)" = 0 ]; then
  DEST=/opt/torrent-search-engine; BIN=/usr/local/bin; APPS=/usr/share/applications
  ICONS=/usr/share/icons/hicolor/512x512/apps
else
  DEST=$HOME/.local/share/torrent-search-engine-app; BIN=$HOME/.local/bin; APPS=$HOME/.local/share/applications
  ICONS=$HOME/.local/share/icons/hicolor/512x512/apps
fi
rm -rf "$DEST"; mkdir -p "$DEST" "$BIN" "$APPS" "$ICONS"
cp -a "$HERE/." "$DEST/"
ln -sf "$DEST/torrent-search-engine" "$BIN/torrent-search-engine"
cp "$HERE/torrent-search-engine.png" "$ICONS/org.gillosaab.TorrentSearch.png"
cat > "$APPS/org.gillosaab.TorrentSearch.desktop" <<EOD
[Desktop Entry]
Type=Application
Name=Torrent Search Engine
Comment=Search public torrent indexes
Exec=$DEST/torrent-search-engine
Icon=org.gillosaab.TorrentSearch
Terminal=false
Categories=Network;FileTransfer;
StartupWMClass=org.gillosaab.TorrentSearch
EOD
echo "Torrent Search Engine installed: open it from your apps menu."
