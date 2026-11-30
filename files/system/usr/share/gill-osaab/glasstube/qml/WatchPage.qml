import QtQuick
import QtQuick.Controls
import "fmt.js" as F

// the watch page: the player on top, then title, channel, buttons, description and comments;
// Up next on the right (or below on a narrow window). Leaving it keeps the video in a mini player.
Item {
    id: w
    property var v: App.video
    property var info: null
    property var upNext: []
    property var votes: null
    property var comments: []
    property bool commentsLoading: false
    property string error: ""
    readonly property bool mini: !App.watching && !!v
    readonly property bool wide: width > 1000
    readonly property real leftW: wide ? width - 24 - 400 - 24 : width - 48
    readonly property real playerH: Math.min(leftW * 9 / 16, height * 0.64)

    visible: !!v
    property int req: -1
    property alias view: pv

    onVChanged: load()
    function load() {
        info = null; upNext = []; votes = null; comments = []; error = ""
        player.setSegments([])
        if (!v) { player.stop(); return }
        var id = v.id
        tube.addHistory(v)
        if (v.path) {  // a download: play the file
            info = {title: v.title, id: id, channel: "", qualities: [], chapters: [], captions: ""}
            player.load(id, v.path, "", {}, tube.positions()[id] || 0)
            return
        }
        req = App.call("video", [id], function (ok, d) {
            if (!w.v || w.v.id !== id) return
            if (!ok) { w.error = d; return }
            w.info = d
            pv.quality = d.stream ? d.stream.height : 0
            pv.captionsUrl = d.captions || ""
            if (d.stream) player.load(id, d.stream.video, d.stream.audio, d.stream.headers, d.resume || 0)
            if (d.captions && tube.settings.captions) { player.addCaptions(d.captions); pv.captionsOn = true }
            else pv.captionsOn = false
        })
        App.call("segments", [id], function (ok, d) { if (ok && w.v && w.v.id === id) { pv.segments = d; player.setSegments(d) } })
        App.call("dislikes", [id], function (ok, d) { if (ok && w.v && w.v.id === id) w.votes = d })
        App.call("related", [v], function (ok, d) { if (ok && w.v && w.v.id === id) w.upNext = d })
    }
    function loadComments() {
        commentsLoading = true
        var id = v.id
        App.call("comments", [id], function (ok, d) { if (w.v && w.v.id === id) { w.commentsLoading = false; w.comments = ok ? d : [] } })
    }
    Connections {
        target: player
        function onEnded() {
            if (pv.sleepLeft < 0) { pv.sleepLeft = 0; return }
            if (tube.settings.autoplay && w.upNext.length) App.play(w.upNext[0])
        }
    }

    Rectangle { anchors.fill: parent; color: Theme.bg; visible: App.watching; opacity: App.fullscreen ? 1 : 0.0 }

    // ---------------------------------------------------------------- details under the player
    Flickable {
        id: details
        visible: App.watching && !App.fullscreen
        x: 24; y: w.playerH + 18
        width: w.leftW; height: w.height - y
        contentHeight: col.implicitHeight + 40
        clip: true
        flickDeceleration: 2600
        ScrollBar.vertical: ScrollBar {}
        Column {
            id: col
            width: parent.width
            spacing: 14
            Text {
                width: parent.width; wrapMode: Text.Wrap
                text: w.info ? w.info.title : (w.v ? w.v.title || "" : "")
                color: Theme.text; font.family: Theme.font; font.pixelSize: 21; font.weight: Font.Bold
            }
            Text {
                visible: w.error !== ""; width: parent.width; wrapMode: Text.Wrap
                text: w.error; color: Theme.accent; font.family: Theme.font; font.pixelSize: 15
            }
            // channel and subscribe
            Item {
                width: parent.width; height: 46
                visible: !!(w.info && w.info.channel)
                Rectangle {
                    id: avatar; width: 42; height: 42; radius: 21
                    gradient: Gradient { GradientStop { position: 0; color: Theme.accent } GradientStop { position: 1; color: Theme.accent2 } }
                    Text { anchors.centerIn: parent; color: "white"; font.pixelSize: 18; font.weight: Font.Bold
                           text: w.info && w.info.channel ? w.info.channel[0].toUpperCase() : "" }
                }
                Column {
                    anchors { left: avatar.right; leftMargin: 12; verticalCenter: parent.verticalCenter }
                    Text { text: w.info ? w.info.channel : ""; color: Theme.text; font.family: Theme.font; font.pixelSize: 16; font.weight: Font.DemiBold }
                    Text { text: w.info && w.info.channel_followers ? w.info.channel_followers + " subscribers" : ""; color: Theme.sub; font.family: Theme.font; font.pixelSize: 13 }
                }
                MouseArea { anchors.fill: avatar; cursorShape: Qt.PointingHandCursor; onClicked: App.openChannel(w.info.channel_id, w.info.channel) }
                GlassButton {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    text: w.info && w.info.subscribed ? "Subscribed" : "Subscribe"
                    accent: !(w.info && w.info.subscribed); icon: w.info && w.info.subscribed ? "check" : ""
                    onClicked: {
                        var on = tube.toggleSubscribe(w.info.channel_id, w.info.channel, "")
                        var i = Object.assign({}, w.info); i.subscribed = on; w.info = i
                        App.toast(on ? "Subscribed to " + i.channel : "Unsubscribed")
                    }
                }
            }
            // buttons
            Flow {
                width: parent.width; spacing: 10
                visible: !!w.info
                GlassButton { icon: "like"; text: F.count(w.votes && w.votes.likes || (w.info ? w.info.likes : 0)) || "Like" }
                GlassButton { icon: "dislike"; visible: tube.settings.dislikes; text: w.votes ? F.count(w.votes.dislikes) : "–" }
                GlassButton {
                    icon: "download"; text: App.downloads[w.v ? w.v.id : ""] ? Math.round(App.downloads[w.v.id].pct) + "%" : "Download"
                    visible: !(w.v && w.v.path) && !(w.info && w.info.live)
                    onClicked: dlMenu.open()
                    Popup {
                        id: dlMenu; y: parent.height + 6; width: 250; padding: 6
                        background: Glass { strong: true; radius: 18 }
                        contentItem: Column {
                            Repeater {
                                model: [{k: "mp4", t: "Video (MP4, up to 1080p)"}, {k: "best", t: "Best quality (up to 4K)"}, {k: "audio", t: "Audio only (M4A)"}]
                                delegate: Item {
                                    width: 238; height: 42
                                    Rectangle { anchors.fill: parent; radius: 12; color: da.containsMouse ? Theme.hover : "transparent" }
                                    Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: modelData.t; color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                                    MouseArea { id: da; anchors.fill: parent; hoverEnabled: true
                                                onClicked: { dlMenu.close(); tube.download(w.v.id, w.info.title, modelData.k, pv.quality || tube.settings.quality) } }
                                }
                            }
                        }
                    }
                }
                GlassButton { icon: "clock"; text: "Watch later"; active: w.info && w.info.watch_later
                              onClicked: { var on = tube.toggleWatchLater(w.v); var i = Object.assign({}, w.info); i.watch_later = on; w.info = i } }
                GlassButton { icon: "link"; text: "Copy link"; onClicked: tube.copy("https://youtu.be/" + w.v.id) }
                GlassButton { icon: "moon"; text: "Sleep timer"; active: pv.sleepLeft !== 0; onClicked: { pv.showControls = true; pv.openSleep() } }
            }
            // description
            Glass {
                width: parent.width
                visible: !!(w.info && (w.info.description || w.info.views))
                height: desc.height + 28; radius: 18
                property bool open: false
                Column {
                    id: desc
                    x: 16; y: 14; width: parent.width - 32; spacing: 6
                    Text { text: [F.views(w.info ? w.info.views : null), F.age(w.info ? w.info.published : 0)].filter(function (x) { return x }).join("  ·  ")
                           color: Theme.text; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold }
                    Text {
                        width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText
                        maximumLineCount: parent.parent.open ? 400 : 3; elide: Text.ElideRight
                        text: w.info ? w.info.description || "" : ""
                        color: Theme.text; font.family: Theme.font; font.pixelSize: 14; lineHeight: 1.15
                    }
                    Text { text: parent.parent.open ? "Show less" : "…more"; color: Theme.sub; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold }
                    Repeater {  // chapters
                        model: parent.parent.open && w.info ? w.info.chapters : []
                        Text { text: F.time(modelData.start) + "   " + modelData.title; color: Theme.accent2; font.family: Theme.font; font.pixelSize: 14
                               MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: player.seek(modelData.start) } }
                    }
                }
                MouseArea { anchors.fill: parent; z: -1; onClicked: parent.open = !parent.open }
            }
            // Up next on a narrow window
            Text { visible: !w.wide && w.upNext.length; text: "Up next"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17; font.weight: Font.Bold }
            Repeater {
                model: w.wide ? [] : w.upNext
                VideoCard { width: col.width; compact: true; v: modelData }
            }
            // comments, loaded on demand
            Row {
                spacing: 10
                Text { text: "Comments"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
                GlassButton { visible: !w.comments.length && !w.commentsLoading && !(w.v && w.v.path); text: "Show"; icon: "comment"; size: 34; onClicked: w.loadComments() }
                BusyIndicator { running: w.commentsLoading; visible: running; width: 30; height: 30 }
            }
            Repeater {
                model: w.comments
                Row {
                    width: col.width; spacing: 12
                    Rectangle { width: 34; height: 34; radius: 17; color: Theme.hover
                        Text { anchors.centerIn: parent; text: (modelData.author.replace("@", "")[0] || "?").toUpperCase(); color: Theme.text; font.pixelSize: 14; font.weight: Font.DemiBold } }
                    Column {
                        width: parent.width - 46; spacing: 3
                        Text { text: modelData.author + "   " + modelData.age; color: Theme.sub; font.family: Theme.font; font.pixelSize: 13 }
                        Text { width: parent.width; wrapMode: Text.Wrap; textFormat: Text.PlainText; text: modelData.text; color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                        Text { visible: modelData.likes !== ""; text: "👍  " + modelData.likes; color: Theme.sub; font.pixelSize: 13 }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- Up next on a wide window
    ListView {
        visible: App.watching && !App.fullscreen && w.wide
        x: w.width - 400 - 12; y: 0; width: 400; height: w.height
        model: w.upNext
        clip: true; spacing: 14
        header: Item { width: 380; height: 40
            Text { y: 4; text: "Up next"; color: Theme.text; font.family: Theme.font; font.pixelSize: 17; font.weight: Font.Bold }
            Row { anchors.right: parent.right; y: 2; spacing: 8
                Text { text: "Autoplay"; color: Theme.sub; font.family: Theme.font; font.pixelSize: 13; anchors.verticalCenter: parent.verticalCenter }
                Toggle { checked: tube.settings.autoplay; onToggled: (on) => tube.setSetting("autoplay", on); scale: 0.8 } } }
        delegate: VideoCard { width: 380; compact: true; v: modelData }
        BusyIndicator { anchors.horizontalCenter: parent.horizontalCenter; y: 80; running: w.upNext.length === 0 && !!w.info && !(w.v && w.v.path); visible: running }
    }

    // ---------------------------------------------------------------- the player itself
    PlayerView {
        id: pv
        v: w.v
        chapters: w.info ? w.info.chapters : []
        qualities: w.info ? w.info.qualities : []
        mini: w.mini
        x: App.fullscreen ? -w.x : w.mini ? w.width - 380 : 24
        y: App.fullscreen ? -w.y : w.mini ? w.height - 230 : 6
        width: App.fullscreen ? w.Window.width : w.mini ? 356 : w.leftW
        height: App.fullscreen ? w.Window.height : w.mini ? 200 : w.playerH
        Behavior on x { enabled: !App.fullscreen; NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
        Behavior on y { enabled: !App.fullscreen; NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
        Behavior on width { enabled: !App.fullscreen; NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
        Behavior on height { enabled: !App.fullscreen; NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
        layer.enabled: w.mini
        onCollapse: App.back()
        onClosed: { player.stop(); App.video = null }
        onQualityPicked: (q) => App.call("streams", [q], function (ok, s) {
            if (ok && s) player.load(w.v.id, s.video, s.audio, s.headers, player.position)
        })
    }
    Rectangle {  // the mini player's glass rim
        visible: w.mini
        x: pv.x - 1; y: pv.y - 1; width: pv.width + 2; height: pv.height + 2
        radius: 17; color: "transparent"; border.color: Theme.stroke; border.width: 1
    }
}
