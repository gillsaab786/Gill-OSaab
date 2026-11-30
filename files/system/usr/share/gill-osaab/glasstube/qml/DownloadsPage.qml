import QtQuick
import QtQuick.Controls

// videos being downloaded and the ones saved (Videos/GlassTube, Music/GlassTube); they play offline
Item {
    id: p
    property var saved: []
    function load() { App.call("downloads", [], function (ok, d) { if (ok) p.saved = d }) }
    Component.onCompleted: load()
    Connections { target: tube; function onDownloadsChanged() { p.load() } }
    readonly property var active: Object.keys(App.downloads)

    ListView {
        anchors { fill: parent; leftMargin: 24; rightMargin: 24 }
        clip: true; spacing: 10
        model: p.saved
        header: Column {
            width: parent ? parent.width : 0; spacing: 10; bottomPadding: 10
            Repeater {
                model: p.active
                Glass {
                    width: parent.width; height: 70; radius: 18
                    Column {
                        x: 18; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 36; spacing: 8
                        Text { text: "Downloading…  " + Math.round(App.downloads[modelData].pct) + "%   " + App.downloads[modelData].detail
                               color: Theme.text; font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold }
                        Rectangle { width: parent.width; height: 6; radius: 3; color: Theme.hover
                            Rectangle { height: 6; radius: 3; width: parent.width * App.downloads[modelData].pct / 100
                                gradient: Gradient { orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: Theme.accent } GradientStop { position: 1; color: Theme.accent2 } } } }
                    }
                }
            }
        }
        delegate: Glass {
            width: ListView.view.width; height: 92; radius: 18
            RoundImage { id: pic; x: 10; y: 10; height: 72; width: 128; radius: 11; source: modelData.thumbnail }
            Column {
                anchors { left: pic.right; leftMargin: 14; right: btns.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
                spacing: 4
                Text { width: parent.width; elide: Text.ElideRight; text: modelData.title; color: Theme.text; font.family: Theme.font; font.pixelSize: 15; font.weight: Font.DemiBold }
                Text { text: (modelData.kind === "audio" ? "Audio · " : "Video · ") + modelData.size; color: Theme.sub; font.family: Theme.font; font.pixelSize: 13 }
            }
            Row {
                id: btns; spacing: 8
                anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter }
                GlassButton { icon: "play"; size: 38; onClicked: App.play({id: modelData.id, title: modelData.title, path: modelData.path, thumbnail: modelData.thumbnail}) }
                GlassButton { icon: "folder"; size: 38; onClicked: tube.showInFolder(modelData.path) }
                GlassButton { icon: "trash"; size: 38; onClicked: tube.deleteDownload(modelData.path) }
            }
        }
        Text {
            anchors.centerIn: parent; visible: p.saved.length === 0 && p.active.length === 0
            text: "Downloaded videos play here without the internet.\nUse Download under any video."
            horizontalAlignment: Text.AlignHCenter; color: Theme.sub; font.family: Theme.font; font.pixelSize: 15
        }
    }
}
