import QtQuick
import QtQuick.Controls

// the "…" menu of a video: watch later, download, copy link, channel
Popup {
    id: m
    property var v: ({})
    width: 250
    padding: 6
    modal: true
    dim: false
    background: Glass { strong: true; radius: 18 }
    function openFor(video, item, x, y) {
        v = video
        var p = item.mapToItem(Overlay.overlay, x, y)
        m.x = Math.min(p.x, Overlay.overlay.width - width - 10)
        m.y = Math.min(p.y, Overlay.overlay.height - 240)
        open()
    }
    contentItem: Column {
        Repeater {
            model: [
                {icon: "clock", text: "Save to Watch later", act: function () { App.toast(tube.toggleWatchLater(m.v) ? "Saved to Watch later" : "Removed from Watch later") }},
                {icon: "download", text: "Download video", act: function () { tube.download(m.v.id, m.v.title, tube.settings.download_format, tube.settings.quality) }},
                {icon: "music", text: "Download audio", act: function () { tube.download(m.v.id, m.v.title, "audio", 0) }},
                {icon: "link", text: "Copy link", act: function () { tube.copy("https://youtu.be/" + m.v.id) }},
                {icon: "subs", text: "Go to channel", act: function () { App.openChannel(m.v.channel_id, m.v.channel) }}
            ]
            delegate: Item {
                width: 238; height: 42
                visible: !(modelData.icon === "subs" && !m.v.channel_id)
                Rectangle { anchors.fill: parent; radius: 12; color: ia.containsMouse ? Theme.hover : "transparent" }
                Row {
                    x: 12; spacing: 12; anchors.verticalCenter: parent.verticalCenter
                    Icon { name: modelData.icon; size: 19; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: modelData.text; color: Theme.text; font.family: Theme.font; font.pixelSize: 14 }
                }
                MouseArea { id: ia; anchors.fill: parent; hoverEnabled: true; onClicked: { m.close(); modelData.act() } }
            }
        }
    }
}
