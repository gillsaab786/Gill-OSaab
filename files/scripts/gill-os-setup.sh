#!/usr/bin/env bash
# Gill(OS) on Bazzite: runs once at image build time. Only adds to Bazzite (GlassTube, a Mac-style
# GNOME look); Bazzite's own services, updater and Game Mode are left exactly as they are.
set -euo pipefail
chmod 0755 /usr/bin/glasstube

python3 - <<'PY'
import ast, configparser, pathlib, re

def gvariant_list(text):
    return [x for x in ast.literal_eval(text.replace("@as ", "")) if isinstance(x, str)]

# what Bazzite already sets (its extensions and Dock apps), so ours add to it instead of replacing it
enabled, favorites = [], []
for f in sorted(pathlib.Path("/etc/dconf/db").glob("*.d/*")) + sorted(pathlib.Path("/usr/share/glib-2.0/schemas").glob("*.gschema.override")):
    if not f.is_file():
        continue
    for line in f.read_text(errors="replace").splitlines():
        m = re.match(r"\s*(enabled-extensions|favorite-apps)\s*=\s*(\[.*\])\s*$", line)
        if m:
            try:
                vals = gvariant_list(m.group(2))
            except (ValueError, SyntaxError):
                continue
            (enabled if m.group(1) == "enabled-extensions" else favorites).extend(vals)

installed = {p.name for p in pathlib.Path("/usr/share/gnome-shell/extensions").glob("*") if p.is_dir()}
want = ["dash-to-dock@micxgx.gmail.com", "blur-my-shell@aunetx"]
for ext in want:
    if ext in installed:
        enabled.append(ext)
# no genie/lamp minimising or burning windows (plain macOS-style windows), and no hot edge at the bottom
# (that's where the Dock is)
NOT = {"compiz-alike-magic-lamp-effect@hermes83.github.com", "compiz-windows-effect@hermes83.github.com",
       "burn-my-windows@schneegans.github.com", "hotedge@jonathan.jdoda.ca"}
enabled = [e for e in dict.fromkeys(enabled) if e not in NOT]
favorites = list(dict.fromkeys(favorites)) or ["org.gnome.Nautilus.desktop", "steam.desktop"]
if "glasstube.desktop" not in favorites:
    favorites.insert(min(2, len(favorites)), "glasstube.desktop")
print("[gill-os] extensions:", enabled)
print("[gill-os] dock apps:", favorites)

lst = lambda xs: "[" + ", ".join(repr(x) for x in xs) + "]"
keyfile = f"""# Gill(OS): a Mac-style GNOME on top of Bazzite (people can still change all of it in Settings)
[org/gnome/shell]
enabled-extensions={lst(enabled)}
favorite-apps={lst(favorites)}

[org/gnome/desktop/wm/preferences]
button-layout='close,minimize,maximize:appmenu'

[org/gnome/desktop/interface]
color-scheme='prefer-dark'
font-name='Inter 11'
show-battery-percentage=true

[org/gnome/desktop/notifications]
show-in-lock-screen=true

[org/gnome/shell/extensions/dash-to-dock]
dock-position='BOTTOM'
extend-height=false
dock-fixed=false
autohide=true
intellihide=true
intellihide-mode='FOCUS_APPLICATION_WINDOWS'
dash-max-icon-size=52
icon-size-fixed=false
apply-custom-theme=false
custom-theme-shrink=true
transparency-mode='FIXED'
background-opacity=0.35
running-indicator-style='DOTS'
show-trash=false
show-mounts=false
click-action='minimize-or-previews'
scroll-action='cycle-windows'
height-fraction=0.9
hot-keys=false

[org/gnome/shell/extensions/blur-my-shell/panel]
blur=true

[org/gnome/shell/extensions/blur-my-shell/dash-to-dock]
blur=true

[org/gnome/shell/extensions/blur-my-shell/overview]
blur=true
"""
d = pathlib.Path("/etc/dconf/db/distro.d")
if not d.exists() and pathlib.Path("/etc/dconf/db/local.d").exists():
    d = pathlib.Path("/etc/dconf/db/local.d")
d.mkdir(parents=True, exist_ok=True)
(d / "zz9-gill-os").write_text(keyfile)
print("[gill-os] wrote", d / "zz9-gill-os")
PY

# the dconf profile must read that database (Bazzite's does; make sure)
prof=/etc/dconf/profile/user
db=$(ls -d /etc/dconf/db/distro.d >/dev/null 2>&1 && echo distro || echo local)
if [ ! -f "$prof" ]; then printf 'user-db:user\nsystem-db:%s\n' "$db" > "$prof"
elif ! grep -q "system-db:$db" "$prof"; then echo "system-db:$db" >> "$prof"; fi
cat "$prof"
dconf update
gtk-update-icon-cache -f /usr/share/icons/hicolor >/dev/null 2>&1 || true
update-desktop-database /usr/share/applications >/dev/null 2>&1 || true
