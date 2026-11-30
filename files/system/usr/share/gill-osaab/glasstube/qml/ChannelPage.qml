import QtQuick
import "fmt.js" as F

Item {
    id: p
    property string cid: App.channel.id || ""
    property var info: null
    property bool loading: false
    property string error: ""
    onCidChanged: load()
    Component.onCompleted: load()
    function load() {
        if (!cid) return
        info = null; loading = true; error = ""
        var id = cid
        App.call("channel", [id], function (ok, d) {
            if (id !== p.cid) return
            p.loading = false
            if (ok) p.info = d; else p.error = d
        })
    }
    Glass {
        id: head
        x: 24; width: parent.width - 48; height: 96; radius: 24
        Rectangle {
            id: av; x: 18; anchors.verticalCenter: parent.verticalCenter; width: 62; height: 62; radius: 31
            gradient: Gradient { GradientStop { position: 0; color: Theme.accent } GradientStop { position: 1; color: Theme.accent2 } }
            Text { anchors.centerIn: parent; color: "white"; font.pixelSize: 26; font.weight: Font.Bold
                   text: ((p.info ? p.info.name : App.channel.name) || "?")[0].toUpperCase() }
        }
        Column {
            anchors { left: av.right; leftMargin: 16; verticalCenter: parent.verticalCenter; right: sub.left; rightMargin: 16 }
            spacing: 3
            Text { width: parent.width; elide: Text.ElideRight; text: p.info ? p.info.name : App.channel.name || ""
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 22; font.weight: Font.Bold }
            Text { width: parent.width; elide: Text.ElideRight; color: Theme.sub; font.family: Theme.font; font.pixelSize: 14
                   text: p.info ? [p.info.followers ? p.info.followers + " subscribers" : "", p.info.description.split("\n")[0]].filter(function (x) { return x }).join("  ·  ") : "" }
        }
        GlassButton {
            id: sub
            anchors { right: parent.right; rightMargin: 18; verticalCenter: parent.verticalCenter }
            visible: !!p.info
            text: p.info && p.info.subscribed ? "Subscribed" : "Subscribe"
            accent: !(p.info && p.info.subscribed); icon: p.info && p.info.subscribed ? "check" : ""
            onClicked: { var on = tube.toggleSubscribe(p.cid, p.info.name, p.info.avatar); var i = Object.assign({}, p.info); i.subscribed = on; p.info = i
                         App.toast(on ? "Subscribed to " + i.name : "Unsubscribed") }
        }
    }
    VideoGrid {
        anchors { fill: parent; topMargin: head.height + 14 }
        videos: p.info ? p.info.videos : []; loading: p.loading; error: p.error
        onRetry: p.load()
    }
}
