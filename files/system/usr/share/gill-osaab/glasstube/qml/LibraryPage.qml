import QtQuick

// History and Watch later (kept on this PC)
Item {
    id: p
    property string tab: "history"
    property var videos: []
    function load() { videos = tab === "history" ? tube.history() : tube.watchLater() }
    Component.onCompleted: load()
    onTabChanged: load()
    Connections { target: App; function onWatchingChanged() { if (!App.watching) p.load() } }
    Row {
        id: tabs
        x: 24; spacing: 8
        Chip { text: "History"; selected: p.tab === "history"; onClicked: p.tab = "history" }
        Chip { text: "Watch later"; selected: p.tab === "later"; onClicked: p.tab = "later" }
    }
    GlassButton {
        anchors { right: parent.right; rightMargin: 24 }
        visible: p.tab === "history" && p.videos.length > 0
        text: "Clear history"; icon: "trash"; size: 34
        onClicked: { tube.clearHistory(); p.load() }
    }
    VideoGrid {
        anchors { fill: parent; topMargin: 48 }
        videos: p.videos
        error: p.tab === "history" ? "Videos you watch show up here." : "Save videos with “Watch later” and find them here."
    }
}
