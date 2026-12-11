# Gill(OS) Shell: roadmap and status

Gill(OS)'s own desktop: our own window manager (`gosaab-wm`, C on wlroots 0.20 + scenefx 0.5)
and our own shell UI (bar, dock, Launchpad, Control Center, notifications, lock screen) in
Qt Quick via Quickshell. Runs on the Gill(OS) Core image (minimal Fedora bootc).

## How work is tested
- `.github/workflows/shell.yml` builds in Fedora 45, runs unit tests, then runs the real
  compositor headless on a software GPU (vkms card + llvmpipe, `WLR_RENDERER_ALLOW_SOFTWARE`),
  opens real apps (foot), takes screenshots with grim and checks them (`shell/tests/run-headless.sh`).
- Slow-motion mode (`GOSAAB_ANIM_SLOWDOWN=10`) captures frames mid-animation.
- Screenshots + logs are force-pushed to the `ci-shots` branch:
  `git fetch --depth 1 origin ci-shots && git --work-tree=/tmp/shots checkout FETCH_HEAD -- .`
- Lessons: link scenefx BEFORE wlroots (both export wlr_scene_*); xdg decoration mode may only be
  set after the toplevel's initial commit; GitHub artifact downloads are blocked from the agent
  workspace, so use the ci-shots branch.

## Gill(OS) on Bazzite (Dec 2026: replaces Gill(OS) Core)

Jas found Core too buggy; Gill(OS) is now Bazzite as it is plus our additions (recipes/gill-os.yml):
GlassTube, a Mac-style GNOME (Dock at the bottom via dash-to-dock, blur-my-shell, close/minimise/maximise
on the left, dark), standard GNOME notifications (cleared one by one or all, like iOS; GlassTube's downloads
are one notification each that updates in place), no custom gestures or genie animations.
Images: ghcr.io/gillsaab786/gill-os (bazzite-deck-gnome: handhelds, Game Mode) and gill-os-desktop
(bazzite-gnome). Install: official Bazzite ISO, then `sudo bootc switch ghcr.io/gillsaab786/gill-os:latest`.
Workflow: gill-os.yml (build + check). GlassTube: "Sign in with Google" window (Qt WebEngine, signin.py),
cookies saved for yt-dlp; signed in, Home shows your YouTube recommendations.
To decide with Jas: retire the old Core/handheld/desktop builds in build.yml (still run on pushes to main).

## Next up (asked by Jas, do these first)

- **GlassTube + Torrent Search Engine for Windows and other Linux**: desktop-apps.yml builds both
  (PyInstaller + libmpv/deno/ffmpeg for GlassTube; Flutter for Torrent) and releases apps-<run>.
  Windows: Torrent uses the desktop (sidebar) layout with Windows' own title bar and its own colour;
  GlassTube keeps data in AppData, plays through WASAPI. CI takes a screenshot tour of both GlassTube builds.
- **Now Feed+** (Jas's app, private repo gillsaab786/Now-feed): not in the public image (it carries his
  set-up). `gosaab-nowfeed` + now-feed-plus.desktop install it on first start: GitHub token
  (~/.config/now-feed-plus/github-token, daily update check from the repo's releases) or the downloaded
  now-feed-plus-linux-x64.tar.gz; libsecret + jsoncpp in common.yml. Tested: tests/test_nowfeed.py.
  To do: try it on the GPD.
- **GlassTube** (YouTube app, Liquid Glass; from the YouTube Plus IPA's feature list): PySide6 + QML,
  libmpv drawn in Qt Quick (basic render loop: libmpv calls back into Python while drawing), yt-dlp
  (kept current from its releases, SHA-256 checked; switch in its Settings), Node.js for YouTube's player code.
  Done: home (subscriptions feed or trending), Explore topics, search/paste a link, channels, subscribe
  (local, no account), history, watch later, resume, Up next + autoplay, mini player, full screen,
  quality/speed/sleep timer/copy link at time, captions, comments, Return YouTube Dislike, SponsorBlock
  auto-skip, hide Shorts, background play switch, downloads (MP4 ≤1080p, best ≤4K, audio) shown in the
  Activity panel, gestures (left = brightness, right = volume, sideways = seek, double-tap skip; each a
  switch), themes Auto/Light/Dark/Black. Tested: tests/test_glasstube.py, glasstube.yml (Fedora packages,
  screenshot tour on glasstube-shots, live check against the site). To do: PiP window, real-site check on the GPD.
VM audit (vm-audit.yml, tools/vm-tour.py): every USB build boots in QEMU/KVM, tours the desktop and every Settings
page, collects journal warnings/errors + AUDIT lines (failed units, sound, apps, Problems, Settings start-up time)
to the vm-shots branch. Round 5 (45741ff) clean: no failed units, Settings opens in 0.9 s, sound sink present,
Bazaar/Bottles install. Still hardware-only: GPD audio codec, touch feel, Game Mode with real Steam, fingerprint.
Done 2026-11-29 (redesign, merged to main): recent apps as Safari-style cards (icon + name above, red X on
hover/tap, next card slides into its place, flick up, scroll; "Clear all" bin with lid on the right); genie into
the bin (genie.h, bands with source boxes) for X/Super+Q/swipe-close; minimise pours into the Dock as a window
picture (drawn by gosaab-wm in layers.docked over the Dock's slot, app icon badge via gs_app_icon_render);
restore and app open pour back out. Gestures: one finger up from the bottom (app follows; high = close; split
or full-screen app above the finger), swipe down on the desktop = Control Centre, Android-style edge back,
three-finger touchpad up = recent apps, two-finger scroll x1.8. Old three-finger touchscreen gestures removed.
Dock Trash has a lid (opens red for windows and deleted files; shell writes its spot to gosaab-trash), Dock
shrinks to fit any number of apps, Launchpad scrolls continuously. Next: test all of it on the GPD.
Done 2026-11-27 (2): Mac-style traffic lights on the RIGHT (green, yellow, red; Jas's choice), macOS size,
symbols on hover, tooltips, green = full screen (title bar reveals at the top), Alt+green/double-click = zoom,
rest on green = layout menu (halves, quarters, thirds, fill & arrange, full screen), corner drags to
quarters. Touch: big glass buttons for 5/10/20/30 min or always after a touch (input.conf touch_buttons),
edge swipes, 3-finger app switch, wvkbd pops up via text-input-v3. VRR on by default. Fingerprint
(fprintd; GPD Win Max 2 CS9711 community driver built in a recipe stage, used via gosaab-fprintd only
when that reader is present; lock screen runs a separate gill-osaab-fprint PAM next to the password).
Face unlock: up to 5 named faces. Google Play registration window (gosaab-android-register). Live
wallpapers (shaders/*.frag -> .qsb at build): Earth (real day/night), Moon (real phase), Dunes (sky
follows the day), Flow (accent + light/dark); stills in GillOSaab-Live. Not tested on real hardware.
Note: shell CI runs Qt's software renderer (QT_QUICK_BACKEND=software): ShaderEffect draws nothing
there, so live wallpapers show their stills in CI; the shaders are checked by qsb at build time.
Live wallpapers 2 (original designs inspired by the Pixel 2018 set, no Google assets): Pluto, City,
Lake, Shore, Bubbles, Shapes. Sun position from location: gosaab-location (nmcli Wi-Fi -> BeaconDB,
else weather city via Open-Meteo geocoding) -> ~/.cache/gill-osaab/location.json, every 3 h.
Bug sweep (Nov 27): apps with no icon showed a blank tile; IconTile now draws a lettered accent squircle.
Installer (Nov 28): progress ring with %, stages and time left (download = network bytes vs layer sizes, write = bytes written to the drive vs image size); log hidden behind "Show details"; sleep inhibited. Every command + output kept in /var/log/gill-osaab/install.log + install.json, carried to the installed system at first start; Settings > Problems > Install summary (and in the copied report; a failed install is a problem). Quiet boot kargs + kernel.printk 3 so kernel text never prints over the screen. USB image shrunk in CI to used + 2 GiB (tools/shrink-usb-image.sh), gosaab-grow-usb grows it to fill the stick on first start (tested in iso.yml on a loop image). Not yet seen on real hardware.
Real GPD (Nov 28): live USB auto-signed into Game Mode and looped (hhd-ui crash each start, session closed, relogin). Live USB now starts in the desktop; Game Mode runs gamescope (not exec), logs to ~/.local/state/gill-osaab/gamemode.log, and after 3 quick failures switches boot to desktop + notifies. serial-getty@ttyS0 masked (I/O error loop). USB shrink rewrites the GPT (plain truncate left an MBR-only table). Open: why Game Mode exits on the GPD (need gamemode.log), tuned-ppd failed (probably clashes with hhd).
Keyboard light (Nov 29): gosaab-kbd-light (logind SetBrightness, no root) + Settings > Appearance > Keyboard (Off/Low/Medium/High), restored at sign-in; row only when /sys/class/leds/*kbd_backlight exists (Fn-key-only keyboards keep the Fn key).
Real GPD, round 2 (Nov 29): Intel AX210 firmware (linux-firmware subpackages are only weak deps); auto screen scale like Windows (gs_auto_scale, GOSAAB_SCALE, Settings > Appearance > Size of text and apps); OSK only after a tap and not while typing (Settings: Automatic/Always/Off) + Hide keyboard pill; resize grips now work over the wallpaper; SSD windows clipped to their geometry (set_clip was on the wrong node); Dock magnification via HoverHandler + divider before open apps; Windows 11 snap layouts on green; Steam kept alive across self-restarts in Game Mode (gosaab-steam-loop); quiet USB boot via bib kernel append; harmless GPD log lines filtered from Problems.
Face unlock (Nov 29): opt-in ordinary camera (camera=any in face.conf, with a warning; IR preferred when present) and scope lock|all (all adds pam_howdy to polkit-1 and sudo; off removes it). Restart sign-in always needs the password.
Nov 29: Clear/Tinted icons via shaders/glassicon.frag (luminance-to-alpha glass, edge light, pointer glint; verified with a GL render, CI is software-only). Settings reorganised (LAYOUT/MOVED, compose() regroups builder sections) in look B "Frosted Cards" (user pick from the design canvas). Block sliders (classic Mac volume pop-up, 16 blocks + %) in the OSD, Control Centre and Smart TDP watts.
SoundViz (audio-reactive) not done. Torrent Search Cloudflare on Linux: lib/desktop/linux_browser.dart
(Brave --app window for Verify, headless --dump-dom with a cookie copy for searches).
Torrent Search Engine (apps/torrent-search, copy of gillsaab786/torrent-search-engine-ipa at fe86afa):
Flutter Linux build with lib/desktop/gill_desktop.dart (glass sidebar, Gill(OS) buttons, accent from
appearance.json, see-through window). Runner patched by gill/patch_runner.py; apps.yml builds, tests
and screenshots it (app-shots branch); recipe stage torrent-app ships it. Cloudflare sources off on
Linux (no web view in Flutter Linux yet).
Done 2026-11-27: Optional Features made real, all off by default: phone link (kde-connect, firewall via
gosaab-features-apply), shared game library (gosaab-library: Steam shortcuts.vdf, tagged Gill(OS)), VRR
(gamescope --adaptive-sync / GOSAAB_VRR in gosaab-wm), suspend-then-hibernate (swap file + sleep.conf,
not with Secure Boot), undervolting (AMD ryzenadj --set-coall, auto-off after a crash in the first 15 min),
smart updates (hourly timer; AC, not metered, not gaming, idle or night). Glasses: gosaab-3d (Azahar/
Dolphin/RPCS3/Virtual Boy SBS 3D + per-emulator depth, 3DS separate windows, Cemu GamePad window),
gosaab-wm puts emulator second screens full-screen on the built-in touchscreen, refresh rate per app
(hz.<app>), Launchpad 3D Games shelf, OSD + banners drawn once per eye in SBS. Widevine opt-in for Brave
(gosaab-widevine). AMOLED black (shell, Settings, Tide Black wallpaper). Still to do: ARM edition.
Done 2026-11-26 (final): compressed memory (zram-generator, zstd, swappiness 180); Settings > Device >
Memory (gosaab-memory: PSS per app, zram savings, Force Close, Free up RAM via gosaab-memory-root);
per-game profiles (gosaab_profiles: Steam AppId/.exe/emulator; TDP, graphics chip, FPS cap via gamescope
atom, Ally light colour; gosaab-config profile set/remove). Not chosen: oomd, Game Boost, backup, signed
updates, Find My, battery history.
Done 2026-11-26: renamed Gill(OS) (display only; ids/paths/XDG_CURRENT_DESKTOP keep gill-osaab; os-release
NAME/PRETTY_NAME); app menu (right-click/hold in Dock + Launchpad: Open/Quit/Keep in Dock/Hide/App Info);
App Info (gosaab-appinfo: Android/Windows/Linux, version, force close, clear cache/data, uninstall; deletes only
inside the app's own folders); hidden apps (appearance.json hiddenApps, Launchpad "Hidden apps" view); Dock
magnification measured at rest + Off/Small/Medium/Large; Game Mode<->Desktop transition (ModeTransition.qml,
chime, Steam startup movie deck_startup.webm from tools/make-transition-media.py); Settings order ends System
Update / Translation Update / Drivers Update / About; one shortcut opens several apps/folders/sites
(group: action); security: switch autologin is now one-time (--restore), clipboard read capped.
Done 2026-11-25 (macOS Tahoe look, from Jas's two videos): original "Tide" wallpaper (light + dark,
tools/make-wallpaper.py; Aurora kept as Classic) drawn by the shell and cross-faded with Dark Mode;
appearance.json shared by shell + Settings (Auto/Light/Dark, accent, icon style Default/Dark/Clear/
Tinted via MultiEffect, Clear/Tinted glass, clear menu bar, wallpaper picker); Dock: clearer glass,
divider, Downloads stack fan, glass Trash (empty/full, drop files, right-click Empty); top-right
volume/brightness pill with draggable slider + device name; Spotlight views (Apps/Files/Actions/
Clipboard, Tab cycles) + clipboard history (gosaab-clipboard, RAM only, skips password managers);
desktop widgets (clock, weather via Open-Meteo, calendar, battery, now playing, CPU/memory); Settings
sidebar glyphs drawn in code, Tahoe Appearance page, Settings follows the accent; rounder windows
(16 px). ROG Ally only: Controller Lights page + gosaab-ally-lights (kernel multicolour LED if present,
else the controller's HID commands; colour, game colour, brightness, colour contrast, effect).
Not possible: Android home-screen widgets / Windows 11 Widgets outside their systems.
Untested on hardware: Ally lights packets, icon-style effects (need GPU; CI renders in software).
Done 2026-11-24 (morning): touch-size window buttons in a glass pill + bigger shell, Bluetooth
batteries + 20%/10% reminders, Brave default (sandboxed, /usr/lib/brave.com), Android on by default
(first sign-in, progress) + Settings on/off, Bazaar + Play Store + Bottles, drivers (printers,
scanners, docks, sensors, fwupd) + every part listed, progress rings (boot screen, notifications,
Settings), platform name prefixes only for duplicates. Later: controller-as-mouse on the desktop
(gosaab-gamepad, View+Menu toggles), Launchpad D-pad selection, Liquid Glass lens (patched scenefx
in subprojects/, `wlr_scene_blur_set_lens`). 3D depth slider (Settings > Glasses, writes 3DS emulator depth). Animations pass: zoom/split/restore glide, open-from-icon zoom, focus shadow fade, sign-in/unlock fades, Alt+Tab switcher, notification slide-out + swipe, dark-mode cross-fade. Drivers: per-category driver updates (e.g. only graphics), auto driver/firmware install at boot, missing drivers listed. Problems page (errors, crashes, failed services, copyable redacted report). Buttons & Shortcuts (any button/combo → app or Game Mode/Desktop; gosaab-hotkeyd). Security: sandbox hardened (pid ns, D-Bus proxy, no /dev/input), autologin escalation fixed, VPN-name injection fixed, SSH off, firewalld, no auto-reboot updates, default-password check, ptrace_scope=1. Rollback button, battery charge limit. Update schedule (daily…yearly, never; everything or drivers only). Driver rollback (firmware version, Flatpak GL commit, system) and driver search (device, built-in drivers index, firmware files). Encrypted install (gosaab-install: bootc to-disk tpm2-luks; account carried over; PIN + recovery key via gosaab-encryption). Core Nvidia edition (akmod open module, 32-bit libs; installer picks it). Intel/AMD extras (microcode, thermald Intel-only, media drivers, gamemode). Best-FPS per GPU (gosaab-fps: DLSS/FSR4/XeSS upgrades, Smooth Motion, GE-Proton). Secure Boot switch (gosaab-secureboot, re-seals TPM). Graphical installer + Windows USB helper. Touch keyboards (lock, login, desktop wvkbd). Sandboxed apps blocked from privileged Wayland protocols; popup-without-parent crash fixed. Polish: volume/brightness bezel (keys + rocker), tile pop, slider stretch, popup content motion, banner fade, kinetic touch scroll in Settings. Haptics (gosaab-haptic via controller rumble). Battery time left at current power (Control Centre, Game Mode panel). Game Mode panel: volume + brightness sliders. Face unlock for the lock screen (Howdy, IR cameras only). Next: fixes from device testing.
Done 2026-11-24: 1 touch, 2 tap/natural scroll (+Settings), 3 pinch/hold to apps, 4 snapping,
5 desktop progress notifications, 7 DXVK + 32/64-bit test, 8 Android setup (multi-window, libndk),
9 sandbox + App Folders, 10 ~/Android + Android download folder. 6 Android notifications (adb bridge), VPN switch + import (Settings, Control Centre), cloud drives
(rclone, several accounts, off by default). Several screens + display settings protocol, XREAL modes (2D/3D/only/extend) with per-app
profiles (emulators -> 3D). Open: lens effect, controller nav in the shell, depth slider.
1. Touchscreen in the desktop (wlr touch events -> clients; tap, drag, scroll) - Ally/GPD screens.
2. libinput setup: tap-to-click, natural scrolling, disable-while-typing (+ Settings switches).
3. Pinch-zoom and 2-finger swipe back/forward in browsers: wlr pointer-gestures protocol
   (forward pinch/hold; only 3+ finger swipes are kept for spaces).
4. Window snapping / split screen: drag to an edge or Super+Left/Right = half screen, corners =
   quarters, macOS-style tile menu on the green button.
5. Download/progress notifications in the desktop: run gosaab-notify-hub's JobView + Unity
   LauncherEntry bridges in the Core desktop too (Chromium, file copies, Steam, Flatpak).
6. Android (Waydroid) notifications, incl. download progress, mirrored to the shell.
7. Windows apps: DXVK + VKD3D-Proton in the .exe sandboxes (gosaab-open) for full-speed DirectX;
   check 32-bit (new WoW64) apps and installers in CI with a test .exe.
8. Android apps: Waydroid multi-window mode on by default (each app its own resizable window,
   full screen on maximise), ARM translation (libndk on AMD/Intel) for ARM-only apps, GPU accel.
9. Every app sandboxed, up to 2 folders each: Settings > Privacy > App folders. Linux apps as
   Flatpaks (Firefox, VLC, Files-picked via portal) with `flatpak override --nofilesystem=home
   --filesystem=<folder>`; Windows apps: bwrap binds in gosaab-open; Android: Waydroid shared
   folder. Default: each app gets only its own folder; picking a file in a dialog still works.
   Steam stays outside the sandbox (games need full speed / controllers).
10. Android files in Files: an "Android" place in the file manager (Download, Pictures, Movies,
   Music, Documents + Android/data/<app>), readable without root (bind mounts with the right
   owner). Settings > Android > Folders: point each Android folder (e.g. Download) at any Linux
   folder you choose (bind mount into ~/.local/share/waydroid/data/media/0).

## Milestones
- [x] **M1 Window manager core**: windows, popups, layer-shell (bar/dock/wallpaper), centred
      placement, maximise/fullscreen, Alt/Super+Tab, Super+Q/Return/F, spring open + fade/shrink
      close animations, rounded corners, shadows, blur, screencopy/xdg-output, clean shutdown.
      CI: 11/11 checks.
- [x] **M2 macOS window chrome**: server-side title bars drawn by gosaab-wm (traffic-light
      close/minimise/zoom buttons, centred title in Inter, rounded corners, inactive dimming),
      SSD for apps that accept it, title bar scales with open/close animations, double-click
      title to zoom, drag to move, resize grips around the frame. CI clicks every button.
- [x] **M3 Shell UI (Quickshell/QML, `shell/quickshell`)**: menu bar (logo menu, app name,
      battery, clock), Dock (magnification, running dots, launch bounce, Launchpad + Trash, click
      to show/hide via wlr-foreign-toplevel-management), frosted glass behind shell panels
      (namespace `gosaab-*`), notification banners + Notification Centre with progress bars,
      Control Centre (Wi-Fi, Bluetooth, Focus, Dark Mode, Game Mode, VPN, Screen Off, Glasses,
      brightness + volume), Spotlight (apps + maths).
- [~] **M4 Motion and spaces**: done: Launchpad, Mission Control (Super+Up / F3), minimise flies
      into the app's Dock icon and back. Spaces: 4 workspaces that slide (Super+1..4, Ctrl+Super+Left/Right,
      Super+Shift+1..4 moves a window, 3-finger swipe; swipe up = Mission Control).
- [~] **M5 System integration**: done: lock screen (ext-session-lock + PAM, Super+L), login
      screen (SDDM theme, Desktop/Game Mode choice), X11 apps via xwayland-satellite (with title
      bars), pointer lock + raw mouse for games, xdg-activation, Game Mode switch
      (`gosaab-game-mode`, SteamOS-compatible `steamos-session-select`). Next: idle lock/dim,
      multi-monitor arrangement, HiDPI scaling UI, controller navigation in the shell.
- Shortcuts: Super+Space Spotlight, Super+G Launchpad, Super+Up Mission Control, Super+1..4 spaces, Super+A Control
  Centre, Super+N notifications, Super+L lock, Super+Q close, Super+M minimise, Super+F zoom,
  Super+Return terminal, Alt/Super+Tab switch.
- [~] **M6 Ship**: done: Core image uses gosaab-wm + shell instead of KDE (`shell/install.sh`,
      `files/core-system`); CI boots the real image (core-smoke.yml); bootable USB image on the
      `core-usb` release (iso.yml; Anaconda ISO blocked: bootc-image-builder lacks Fedora 45
      installer defs). Idle dim/lock via swayidle + idle-inhibit. Liquid Glass panels (GlassRim). Settings > Game
      Mode: start in Game Mode/Desktop/Ask, TDP via Handheld Daemon, frame generation (lsfg-vk),
      Decky install. Next: Liquid Glass lens/refraction shader in gosaab-wm, workspaces,
      controller navigation, multi-monitor; installer ISO, first-boot setup, test on GPD
      Win Max 2 and ROG Ally, performance pass (idle RAM/CPU, frame pacing).
