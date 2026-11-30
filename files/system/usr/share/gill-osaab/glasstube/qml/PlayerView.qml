import QtQuick
import QtQuick.Controls
import GlassTube
import "fmt.js" as F

// the video with glass controls and gestures:
//   tap = show/hide controls, double-tap left/right = back/forward, drag sideways = seek,
//   drag up/down on the left = screen brightness, on the right = volume (both can be turned off in Settings)
Item {
    id: pv
    property var v: ({})
    property bool mini: false
    property var chapters: []
    property var segments: []
    property var qualities: []
    property int quality: 0
    property bool captionsOn: false
    property string captionsUrl: ""
    property int sleepLeft: 0            // minutes; -1 = at the end of this video
    signal collapse()
    signal closed()
    signal qualityPicked(int q)

    readonly property bool started: player.position > 0.2 || player.duration > 0
    property bool showControls: true
    readonly property var s: tube.settings

    function openMenu() { poke(); menu.open() }
    function closeMenu() { menu.close() }
    function showLevel(kind) { level.icon = kind === "bright" ? "sun" : "volume"; level.value = 0.6; level.show() }
    function openSleep() { menu.section = "sleep"; menu.open() }
    function poke() { showControls = true; hideTimer.restart() }
    Timer { id: hideTimer; interval: 3200; onTriggered: if (!player.paused && !menu.opened) pv.showControls = false }
    Connections { target: player; function onPausedChanged() { if (player.paused) pv.showControls = true; else hideTimer.restart() } }

    Rectangle { anchors.fill: parent; color: "black"; radius: pv.mini ? 16 : 0 }
    VideoSurface { id: surface; anchors.fill: parent; source: player; visible: player.available }
    Image {  // poster until the first frame
        anchors.fill: parent
        source: pv.v && pv.v.thumbnail ? pv.v.thumbnail : ""
        fillMode: Image.PreserveAspectFit
        opacity: pv.started ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: 300 } }
    }
    BusyIndicator { anchors.centerIn: parent; running: player.buffering || (!pv.started && !!pv.v); visible: running }

    // ---------------------------------------------------------------- gestures
    MouseArea {
        id: touch
        anchors.fill: parent
        hoverEnabled: true
        property real sx; property real sy; property real startPos; property string mode: ""
        property real lastY
        onPositionChanged: (m) => {
            if (!pressed) { if (!pv.mini) pv.poke(); return }
            var dx = m.x - sx, dy = m.y - sy
            if (mode === "" && Math.abs(dx) + Math.abs(dy) > 14 && !pv.mini) {
                if (Math.abs(dx) > Math.abs(dy)) mode = pv.s.gesture_seek && player.duration ? "seek" : "none"
                else if (sx < width / 2) mode = pv.s.gesture_brightness ? "bright" : "none"
                else mode = pv.s.gesture_volume ? "vol" : "none"
                lastY = m.y
            }
            if (mode === "seek") {
                seekPreview.value = Math.max(0, Math.min(player.duration, startPos + dx / width * Math.min(player.duration, 300)))
                seekPreview.visible = true
            } else if (mode === "bright" || mode === "vol") {
                var d = (lastY - m.y) / (height * 0.8)
                lastY = m.y
                level.icon = mode === "bright" ? "sun" : "volume"
                level.value = mode === "bright" ? tube.brightness(d) : tube.volume(d)
                level.show()
            }
        }
        onPressed: (m) => { sx = m.x; sy = m.y; startPos = player.position; mode = "" }
        onReleased: {
            if (mode === "seek") { player.seek(seekPreview.value); seekPreview.visible = false }
            if (mode !== "") tapTimer.stop()
        }
        onClicked: (m) => {
            if (mode !== "") return
            if (pv.mini) { App.watching = true; return }
            if (tapTimer.running) {  // second tap: jump
                tapTimer.stop()
                var n = pv.s.double_tap_seek || 0
                if (n > 0) {
                    var fwd = m.x > width / 2
                    player.seekBy(fwd ? n : -n)
                    ripple.flash(fwd, n)
                }
            } else tapTimer.restart()
        }
        Timer { id: tapTimer; interval: 260; onTriggered: pv.showControls ? (pv.showControls = false) : pv.poke() }
    }

    // ---------------------------------------------------------------- controls
    Item {
        id: controls
        anchors.fill: parent
        opacity: pv.showControls || player.paused ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        Rectangle {  // shade so white controls read on bright video
            anchors.fill: parent; radius: pv.mini ? 16 : 0
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.45) }
                GradientStop { position: 0.3; color: Qt.rgba(0, 0, 0, 0.08) }
                GradientStop { position: 0.7; color: Qt.rgba(0, 0, 0, 0.08) }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.6) }
            }
        }
        // top row
        Row {
            visible: !pv.mini
            anchors { left: parent.left; top: parent.top; margins: 14 }
            spacing: 10
            GlassButton { icon: App.fullscreen ? "back" : "back"; size: 40; tint: "white"; onClicked: App.fullscreen ? (App.fullscreen = false) : pv.collapse() }
            Text {
                visible: App.fullscreen
                anchors.verticalCenter: parent.verticalCenter
                width: pv.width - 330; elide: Text.ElideRight
                text: pv.v ? pv.v.title || "" : ""; color: "white"
                font.family: Theme.font; font.pixelSize: 18; font.weight: Font.DemiBold
            }
        }
        Row {
            visible: !pv.mini
            anchors { right: parent.right; top: parent.top; margins: 14 }
            spacing: 10
            Glass {
                visible: pv.sleepLeft !== 0
                height: 40; width: sl.implicitWidth + 24; radius: 20
                Text { id: sl; anchors.centerIn: parent; color: "white"; font.family: Theme.font; font.pixelSize: 13
                       text: "☾ " + (pv.sleepLeft < 0 ? "end of video" : pv.sleepLeft + " min") }
            }
            GlassButton { icon: "captions"; size: 40; tint: "white"; active: pv.captionsOn; visible: pv.captionsUrl !== ""
                          onClicked: { pv.captionsOn = !pv.captionsOn; player.setCaptions(pv.captionsOn); pv.poke() } }
            GlassButton { icon: "gear"; size: 40; tint: "white"; onClicked: { menu.open(); pv.poke() } }
        }
        // middle
        Row {
            anchors.centerIn: parent
            spacing: pv.mini ? 18 : 46
            GlassButton { visible: !pv.mini; icon: "back10"; size: 56; tint: "white"; anchors.verticalCenter: parent.verticalCenter
                          onClicked: { player.seekBy(-(pv.s.double_tap_seek || 10)); pv.poke() } }
            GlassButton { icon: player.paused ? "play" : "pause"; size: pv.mini ? 46 : 74; tint: "white"
                          onClicked: { player.toggle(); pv.poke() } }
            GlassButton { visible: !pv.mini; icon: "fwd10"; size: 56; tint: "white"; anchors.verticalCenter: parent.verticalCenter
                          onClicked: { player.seekBy(pv.s.double_tap_seek || 10); pv.poke() } }
        }
        GlassButton {  // mini player: close
            visible: pv.mini
            anchors { right: parent.right; top: parent.top; margins: 8 }
            icon: "close"; size: 32; tint: "white"; onClicked: pv.closed()
        }
        // bottom: time and seek bar
        Item {
            id: bar
            visible: !pv.mini
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 16 }
            height: 50
            Text {
                id: times
                anchors { left: parent.left; top: parent.top }
                color: "white"; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.Medium
                text: pv.v && pv.v.live ? "● LIVE" : F.time(player.position) + "  /  " + F.time(player.duration)
            }
            Text {
                anchors { left: times.right; leftMargin: 12; top: parent.top; right: fsBtn.left; rightMargin: 12 }
                elide: Text.ElideRight; color: Qt.rgba(1, 1, 1, 0.8); font.family: Theme.font; font.pixelSize: 14
                text: {
                    var t = "", c = pv.chapters
                    for (var i = 0; i < c.length; i++) if (c[i].start <= player.position) t = c[i].title
                    return t ? "·  " + t : ""
                }
            }
            GlassButton { id: fsBtn; anchors { right: parent.right; top: parent.top; topMargin: -10 }
                          icon: App.fullscreen ? "exitfs" : "fullscreen"; size: 36; tint: "white"
                          onClicked: App.fullscreen = !App.fullscreen }
            SeekBar {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
                duration: player.duration; position: player.position; buffered: player.buffered
                chapters: pv.chapters; segments: pv.segments
                onSeek: (t) => { player.seek(t); pv.poke() }
                onDragging: pv.poke()
            }
        }
    }
    // the mini player's own thin progress line
    Rectangle {
        visible: pv.mini; anchors { left: parent.left; bottom: parent.bottom; leftMargin: 12; bottomMargin: 6 }
        height: 3; radius: 2; color: Theme.accent
        width: (parent.width - 24) * (player.duration ? player.position / player.duration : 0)
    }

    // ---------------------------------------------------------------- feedback
    Glass {
        id: seekPreview
        property real value: 0
        visible: false
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -parent.height * 0.22
        width: sp.implicitWidth + 36; height: 48; radius: 24; strong: true
        Text { id: sp; anchors.centerIn: parent; color: Theme.text; font.family: Theme.font; font.pixelSize: 20; font.weight: Font.DemiBold
               text: F.time(seekPreview.value) + "  /  " + F.time(player.duration) }
    }
    Glass {
        id: level
        property string icon: "sun"
        property real value: 0
        function show() { opacity = 1; levelHide.restart() }
        opacity: 0
        Behavior on opacity { NumberAnimation { duration: 180 } }
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 22 }
        width: 230; height: 46; radius: 23; strong: true
        Row {
            anchors.centerIn: parent; spacing: 12
            Icon { name: level.icon; size: 22; anchors.verticalCenter: parent.verticalCenter }
            Rectangle {
                width: 150; height: 6; radius: 3; anchors.verticalCenter: parent.verticalCenter
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.2) : Qt.rgba(0, 0, 0, 0.12)
                Rectangle { width: parent.width * level.value; height: parent.height; radius: 3; color: Theme.text }
            }
        }
        Timer { id: levelHide; interval: 900; onTriggered: level.opacity = 0 }
    }
    Item {
        id: ripple
        anchors.fill: parent
        property bool fwd: true
        property int n: 10
        function flash(f, k) { fwd = f; n = k; anim.restart() }
        Rectangle {
            id: blob
            width: parent.width * 0.42; height: parent.height * 1.3; radius: height / 2
            x: ripple.fwd ? parent.width - width * 0.75 : -width * 0.25
            anchors.verticalCenter: parent.verticalCenter
            color: Qt.rgba(1, 1, 1, 0.14); opacity: 0
            Text { anchors.centerIn: parent; anchors.horizontalCenterOffset: ripple.fwd ? -parent.width * 0.12 : parent.width * 0.12
                   color: "white"; font.family: Theme.font; font.pixelSize: 17; font.weight: Font.DemiBold
                   text: (ripple.fwd ? "▸▸  " : "◂◂  ") + ripple.n + " s" }
        }
        SequentialAnimation { id: anim
            NumberAnimation { target: blob; property: "opacity"; to: 1; duration: 90 }
            PauseAnimation { duration: 380 }
            NumberAnimation { target: blob; property: "opacity"; to: 0; duration: 260 }
        }
    }
    Glass {
        id: toast
        property string text
        function show(t) { text = t; opacity = 1; toastHide.restart() }
        opacity: 0; visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        anchors { left: parent.left; bottom: parent.bottom; margins: 18; bottomMargin: 74 }
        width: tt.implicitWidth + 30; height: 40; radius: 20; strong: true
        Text { id: tt; anchors.centerIn: parent; text: toast.text; color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
        Timer { id: toastHide; interval: 2600; onTriggered: toast.opacity = 0 }
    }
    Connections {
        target: player
        function onSkipped(cat) {
            var names = {sponsor: "sponsor", selfpromo: "self-promotion", interaction: "subscribe reminder",
                         intro: "intro", outro: "end cards", preview: "preview", music_offtopic: "non-music part", filler: "filler"}
            toast.show("Skipped " + (names[cat] || cat))
        }
        function onError(msg) { toast.show(msg) }
    }

    // ---------------------------------------------------------------- the ⚙ menu
    Popup {
        id: menu
        parent: pv
        x: pv.width - width - 14; y: 62
        width: 280; height: Math.min(pv.height - 76, content.implicitHeight + 12)
        padding: 6
        background: Glass { strong: true; radius: 20 }
        property string section: ""
        onClosed: section = ""
        contentItem: Flickable {
            contentHeight: content.implicitHeight; clip: true
            Column {
                id: content
                width: parent.width
                Repeater {
                    model: menu.section === "quality" ? pv.qualities.map(function (q) { return {label: q + "p", value: q, on: q === pv.quality} })
                         : menu.section === "speed" ? [0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 3].map(function (q) { return {label: q === 1 ? "Normal" : q + "×", value: q, on: q === pv.speed} })
                         : menu.section === "sleep" ? [{label: "Off", value: 0}, {label: "15 minutes", value: 15}, {label: "30 minutes", value: 30},
                                                       {label: "45 minutes", value: 45}, {label: "1 hour", value: 60}, {label: "End of this video", value: -1}]
                                                       .map(function (o) { o.on = o.value === pv.sleepLeft; return o })
                         : [{label: "Quality", value: "quality", detail: pv.quality ? pv.quality + "p" : "Auto"},
                            {label: "Playback speed", value: "speed", detail: pv.speed === 1 ? "Normal" : pv.speed + "×"},
                            {label: "Sleep timer", value: "sleep", detail: pv.sleepLeft === 0 ? "Off" : pv.sleepLeft < 0 ? "End of video" : pv.sleepLeft + " min"},
                            {label: "Copy link at current time", value: "copy", detail: ""}]
                    delegate: Item {
                        width: content.width; height: 44
                        Rectangle { anchors.fill: parent; radius: 12; color: ia.containsMouse ? Theme.hover : "transparent" }
                        Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: modelData.label; color: Theme.text
                               font.family: Theme.font; font.pixelSize: 15; font.weight: modelData.on ? Font.DemiBold : Font.Normal }
                        Text { anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                               text: modelData.detail || ""; color: Theme.sub; font.family: Theme.font; font.pixelSize: 14 }
                        Icon { visible: !!modelData.on; name: "check"; size: 18; color: Theme.accent
                               anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } }
                        MouseArea {
                            id: ia; anchors.fill: parent; hoverEnabled: true
                            onClicked: {
                                var val = modelData.value
                                if (menu.section === "") {
                                    if (val === "copy") { tube.copy("https://youtu.be/" + pv.v.id + "?t=" + Math.floor(player.position)); menu.close() }
                                    else menu.section = val
                                } else if (menu.section === "quality") { pv.quality = val; pv.qualityPicked(val); menu.close() }
                                else if (menu.section === "speed") { pv.speed = val; player.setSpeed(val); menu.close() }
                                else if (menu.section === "sleep") { pv.sleepLeft = val; sleepTimer.restart(); menu.close()
                                                                     if (val) toast.show(val < 0 ? "Stopping at the end of this video" : "Stopping in " + val + " minutes") }
                            }
                        }
                    }
                }
            }
        }
    }
    property real speed: s.speed || 1
    Timer {  // sleep timer: counts minutes
        id: sleepTimer; interval: 60000; repeat: true; running: pv.sleepLeft > 0
        onTriggered: { pv.sleepLeft -= 1; if (pv.sleepLeft <= 0) { pv.sleepLeft = 0; player.setPaused(true); toast.show("Sleep timer: paused") } }
    }
}
